#include "McpServer.h"
#include "McpBridge.h"
#include "McpTools.h"
#include "third_party/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")

using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;

static std::atomic<bool> g_wsa_started{false};

void CleanupWsa() {
	if (g_wsa_started.exchange(false)) {
		WSACleanup();
	}
}

void ShutdownNative(NativeSocket s) {
	if (s == kInvalidSocket) return;
	shutdown(s, SD_BOTH);
}

void CloseNative(NativeSocket s) {
	if (s == kInvalidSocket) return;
	closesocket(s);
}

int NativeSocketError() {
	return WSAGetLastError();
}

int RecvNative(NativeSocket s, char *buf, int len) {
	return recv(s, buf, len, 0);
}
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>

using NativeSocket = int;
constexpr NativeSocket kInvalidSocket = -1;

void CleanupWsa() {}

void ShutdownNative(NativeSocket s) {
	if (s == kInvalidSocket) return;
	shutdown(s, SHUT_RDWR);
}

void CloseNative(NativeSocket s) {
	if (s == kInvalidSocket) return;
	close(s);
}

int NativeSocketError() {
	return errno;
}

int RecvNative(NativeSocket s, char *buf, int len) {
	return static_cast<int>(read(s, buf, static_cast<size_t>(len)));
}
#endif

using json = nlohmann::json;

namespace {

constexpr size_t kMaxHeaderBytes   = 65536;
constexpr size_t kMaxBodyBytes     = 4194304; // 4 MiB
constexpr int    kSocketTimeoutSec = 8;

bool SendAll(NativeSocket sock, const char *data, size_t len) {
	size_t sent = 0;
	while (sent < len) {
		int n = send(sock, data + sent, static_cast<int>(len - sent), 0);
		if (n <= 0) {
#ifdef _WIN32
			if (WSAGetLastError() == WSAEWOULDBLOCK) continue;
#endif
			return false;
		}
		sent += static_cast<size_t>(n);
	}
	return true;
}

std::string BuildHttpResponse(int status, const char *status_text, const char *content_type,
                              const std::string &body, const std::string &extra_headers = std::string()) {
	std::string head;
	head.reserve(body.size() + 256);
	head += "HTTP/1.1 ";
	head += std::to_string(status);
	head += ' ';
	head += status_text;
	head += "\r\n";
	if (content_type && content_type[0] != '\0') {
		head += "Content-Type: ";
		head += content_type;
		head += "\r\n";
	}
	head += "Content-Length: ";
	head += std::to_string(body.size());
	head += "\r\nConnection: close\r\nCache-Control: no-store\r\n";
	head += extra_headers;
	head += "\r\n";
	head += body;
	return head;
}

bool SendPlainText(NativeSocket sock, int status, const char *status_text, const std::string &body,
                   const std::string &extra_headers = std::string()) {
	const std::string resp = BuildHttpResponse(status, status_text, "text/plain", body, extra_headers);
	return SendAll(sock, resp.data(), resp.size());
}

bool HasHeader(const std::string &lower_headers, const char *name_lower) {
	const std::string needle = std::string(name_lower) + ":";
	size_t pos = lower_headers.find("\r\n");
	if (pos == std::string::npos) return false;
	pos += 2;
	while (pos < lower_headers.size()) {
		size_t line_end = lower_headers.find("\r\n", pos);
		if (line_end == std::string::npos) line_end = lower_headers.size();
		if (line_end - pos >= needle.size() &&
		    lower_headers.compare(pos, needle.size(), needle) == 0) {
			return true;
		}
		pos = line_end + 2;
	}
	return false;
}

std::string HeaderValue(const std::string &raw_headers, const std::string &lower_headers,
                        const char *name_lower) {
	const std::string needle = std::string(name_lower) + ":";
	size_t pos = lower_headers.find("\r\n");
	if (pos == std::string::npos) return std::string();
	pos += 2;
	while (pos < lower_headers.size()) {
		size_t line_end = lower_headers.find("\r\n", pos);
		if (line_end == std::string::npos) line_end = lower_headers.size();
		if (line_end - pos >= needle.size() &&
		    lower_headers.compare(pos, needle.size(), needle) == 0) {
			std::string value = raw_headers.substr(pos + needle.size(), line_end - pos - needle.size());
			const size_t first = value.find_first_not_of(" \t");
			if (first == std::string::npos) return std::string();
			const size_t last = value.find_last_not_of(" \t");
			return value.substr(first, last - first + 1);
		}
		pos = line_end + 2;
	}
	return std::string();
}

json MakeJsonRpcError(int code, const std::string &message, const json &id) {
	json out;
	out["jsonrpc"] = "2.0";
	out["id"]      = id;
	json error;
	error["code"]    = code;
	error["message"] = message;
	out["error"]     = std::move(error);
	return out;
}

json MakeJsonRpcResult(const json &id, const json &result) {
	json out;
	out["jsonrpc"] = "2.0";
	out["id"]      = id;
	out["result"]  = result;
	return out;
}

bool VersionAccepted(const std::string &pv) {
	return pv.compare(0, 5, "2024-") == 0 || pv.compare(0, 5, "2025-") == 0 ||
	       pv.compare(0, 5, "2026-") == 0;
}

// Handles one JSON-RPC payload. Fills out_body/http_status; is_notification is
// true when no JSON body should be sent (HTTP 202 Accepted).
void HandleJsonRpc(const std::string &body, McpBridge *bridge, std::string &out_body,
                   int &http_status, bool &is_notification) {
	json req = json::parse(body, nullptr, false);
	if (req.is_discarded()) {
		out_body    = MakeJsonRpcError(-32700, "Parse error", nullptr).dump();
		http_status = 200;
		is_notification = false;
		return;
	}
	if (!req.is_object()) {
		out_body    = MakeJsonRpcError(-32600, "Invalid Request", nullptr).dump();
		http_status = 200;
		is_notification = false;
		return;
	}

	const bool has_id = req.contains("id") && !req["id"].is_null();
	const json id     = has_id ? req["id"] : json(nullptr);

	std::string method;
	if (req.contains("method") && req["method"].is_string()) {
		method = req["method"].get<std::string>();
	}
	if (method.empty()) {
		out_body    = MakeJsonRpcError(-32600, "Invalid Request", id).dump();
		http_status = 200;
		is_notification = false;
		return;
	}

	json params = (req.contains("params") && req["params"].is_object())
	              ? req["params"]
	              : json::object();

	// Notifications (no id, or "notifications/" prefix) get 202 with no body.
	if (!has_id || method.compare(0, 14, "notifications/") == 0) {
		is_notification = true;
		http_status     = 202;
		out_body.clear();
		return;
	}

	http_status     = 200;
	is_notification = false;

	if (method == "initialize") {
		std::string pv = params.value("protocolVersion", std::string("2025-06-18"));
		if (!VersionAccepted(pv)) {
			pv = "2025-06-18";
		}
		json tools_cap;
		tools_cap["listChanged"] = false;
		json capabilities;
		capabilities["tools"] = std::move(tools_cap);
		json server_info;
		server_info["name"]    = "openboardview";
		server_info["version"] = "10.1.32";
		json result;
		result["protocolVersion"] = pv;
		result["capabilities"]    = std::move(capabilities);
		result["serverInfo"]      = std::move(server_info);
		result["instructions"]    = McpServerInstructions();
		out_body = MakeJsonRpcResult(id, std::move(result)).dump();
		return;
	}

	if (method == "ping") {
		out_body = MakeJsonRpcResult(id, json::object()).dump();
		return;
	}

	if (method == "tools/list") {
		json tools = json::parse(McpToolsListJson(), nullptr, false);
		if (tools.is_discarded()) {
			tools = json::array();
		}
		json result;
		result["tools"] = std::move(tools);
		out_body = MakeJsonRpcResult(id, std::move(result)).dump();
		return;
	}

	if (method == "tools/call") {
		const std::string tool_name = params.value("name", std::string());
		if (tool_name.empty()) {
			out_body = MakeJsonRpcError(-32602, "Missing tool name", id).dump();
			return;
		}
		if (!bridge) {
			json text_item;
			text_item["type"] = "text";
			text_item["text"] = "MCP bridge not available";
			json content = json::array();
			content.push_back(std::move(text_item));
			json result;
			result["content"] = std::move(content);
			result["isError"] = true;
			out_body = MakeJsonRpcResult(id, std::move(result)).dump();
			return;
		}
		const json args = (params.contains("arguments") && params["arguments"].is_object())
		                  ? params["arguments"]
		                  : json::object();
		const McpToolResult res = McpCallTool(tool_name, args.dump(), *bridge);
		json text_item;
		text_item["type"] = "text";
		text_item["text"] = res.text;
		json content = json::array();
		content.push_back(std::move(text_item));
		json result;
		result["content"] = std::move(content);
		result["isError"] = res.is_error;
		out_body = MakeJsonRpcResult(id, std::move(result)).dump();
		return;
	}

	if (method == "resources/list") {
		json result;
		result["resources"] = json::array();
		out_body = MakeJsonRpcResult(id, std::move(result)).dump();
		return;
	}
	if (method == "resources/templates/list") {
		json result;
		result["resourceTemplates"] = json::array();
		out_body = MakeJsonRpcResult(id, std::move(result)).dump();
		return;
	}
	if (method == "prompts/list") {
		json result;
		result["prompts"] = json::array();
		out_body = MakeJsonRpcResult(id, std::move(result)).dump();
		return;
	}
	if (method == "logging/setLevel") {
		out_body = MakeJsonRpcResult(id, json::object()).dump();
		return;
	}

	// server/discover and everything else: not found, so clients fall back.
	out_body = MakeJsonRpcError(-32601, "Method not found", id).dump();
}

} // namespace

McpServer::McpServer()  = default;
McpServer::~McpServer() { Shutdown(); }

void McpServer::Configure(bool enabled, int port, McpBridge *bridge) {
	const int effective_port = (port > 0) ? std::min(port, 65535) : kDefaultPort;
	if (enabled_ == enabled && desired_port_ == effective_port && bridge_ == bridge) {
		return;
	}
	Stop();
	enabled_     = enabled;
	desired_port_ = effective_port;
	bridge_      = bridge;
	if (enabled_) {
		Start(desired_port_, bridge_);
	}
}

void McpServer::Start(int port, McpBridge *bridge) {
#ifdef _WIN32
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		last_error_ = "WSAStartup failed";
		return;
	}
	g_wsa_started.store(true);
#endif

	NativeSocket sock = socket(AF_INET, SOCK_STREAM, 0);
	if (sock == kInvalidSocket) {
		last_error_ = "socket() failed (error " + std::to_string(NativeSocketError()) + ")";
		CleanupWsa();
		return;
	}

	const int reuse = 1;
	setsockopt(sock, SOL_SOCKET, SO_REUSEADDR,
	           reinterpret_cast<const char *>(&reuse), static_cast<int>(sizeof(reuse)));

	sockaddr_in addr{};
	addr.sin_family      = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	addr.sin_port        = htons(static_cast<unsigned short>(port));

	if (bind(sock, reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) != 0) {
		last_error_ = "Cannot bind 127.0.0.1:" + std::to_string(port) +
		              " (error " + std::to_string(NativeSocketError()) + ")";
		CloseNative(sock);
		CleanupWsa();
		return;
	}

	if (listen(sock, SOMAXCONN) != 0) {
		last_error_ = "listen() failed (error " + std::to_string(NativeSocketError()) + ")";
		CloseNative(sock);
		CleanupWsa();
		return;
	}

	if (port == 0) {
		sockaddr_in bound{};
		int len = sizeof(bound);
		port_ = (getsockname(sock, reinterpret_cast<sockaddr *>(&bound), &len) == 0)
		        ? static_cast<int>(ntohs(bound.sin_port))
		        : port;
	} else {
		port_ = port;
	}
	(void)bridge;

	listen_socket_.store(static_cast<intptr_t>(sock));
	stop_.store(false);
	running_.store(true);
	last_error_.clear();
	thread_ = std::thread(&McpServer::AcceptLoop, this);
}

void McpServer::Stop() {
	stop_.store(true);
	const intptr_t invalid = static_cast<intptr_t>(kInvalidSocket);
	const intptr_t prev = listen_socket_.exchange(invalid);
	if (prev != invalid) {
		const NativeSocket s = static_cast<NativeSocket>(prev);
		ShutdownNative(s);
		CloseNative(s);
	}
	if (thread_.joinable()) {
		thread_.join();
	}
	running_.store(false);
	stop_.store(false);
	CleanupWsa();
}

void McpServer::Shutdown() {
	Stop();
	enabled_ = false;
	bridge_  = nullptr;
}

void McpServer::AcceptLoop() {
	const intptr_t invalid = static_cast<intptr_t>(kInvalidSocket);
	while (!stop_.load()) {
		const intptr_t sock_val = listen_socket_.load();
		if (sock_val == invalid) break;
		const NativeSocket listen_sock = static_cast<NativeSocket>(sock_val);

		fd_set read_fds;
		FD_ZERO(&read_fds);
		FD_SET(listen_sock, &read_fds);
		timeval tv{};
		tv.tv_sec  = 0;
		tv.tv_usec = 200000; // 200 ms poll interval for portable shutdown wakeup
#ifdef _WIN32
		const int sel = select(0, &read_fds, nullptr, nullptr, &tv);
#else
		const int sel = select(listen_sock + 1, &read_fds, nullptr, nullptr, &tv);
#endif
		if (sel <= 0) {
			if (stop_.load()) break;
			continue;
		}

		const NativeSocket client = accept(listen_sock, nullptr, nullptr);
		if (client == kInvalidSocket) {
			if (stop_.load()) break;
			continue; // transient error; keep serving
		}
		HandleClient(static_cast<intptr_t>(client));
		CloseNative(client);
	}
}

void McpServer::HandleClient(intptr_t client_socket) {
	const NativeSocket sock = static_cast<NativeSocket>(client_socket);
	if (sock == kInvalidSocket) return;

#ifdef _WIN32
	DWORD timeout_ms = kSocketTimeoutSec * 1000;
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
	           reinterpret_cast<const char *>(&timeout_ms), static_cast<int>(sizeof(timeout_ms)));
	setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO,
	           reinterpret_cast<const char *>(&timeout_ms), static_cast<int>(sizeof(timeout_ms)));
#else
	timeval tv{};
	tv.tv_sec  = kSocketTimeoutSec;
	tv.tv_usec = 0;
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif

	// Read request headers until "\r\n\r\n".
	std::string buf;
	size_t header_end = std::string::npos;
	char chunk[4096];
	while (header_end == std::string::npos) {
		if (buf.size() >= kMaxHeaderBytes) {
			SendPlainText(sock, 431, "Request Header Fields Too Large", "Header too large\n");
			return;
		}
		const int n = RecvNative(sock, chunk, static_cast<int>(sizeof(chunk)));
		if (n <= 0) return; // client closed or timed out
		buf.append(chunk, static_cast<size_t>(n));
		header_end = buf.find("\r\n\r\n");
	}

	const std::string head          = buf.substr(0, header_end);
	std::string body                = buf.substr(header_end + 4); // body bytes already buffered
	const std::string lower_headers = [&head] {
		std::string h = head;
		for (char &c : h) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return h;
	}();

	// Request line: METHOD SP PATH SP HTTP/1.x
	std::string method;
	std::string path;
	{
		const size_t sp1 = head.find(' ');
		const size_t sp2 = (sp1 == std::string::npos) ? std::string::npos : head.find(' ', sp1 + 1);
		if (sp1 == std::string::npos || sp2 == std::string::npos) {
			SendPlainText(sock, 400, "Bad Request", "Malformed request line\n");
			return;
		}
		method = head.substr(0, sp1);
		path   = head.substr(sp1 + 1, sp2 - sp1 - 1);
	}
	const size_t query_pos = path.find('?');
	if (query_pos != std::string::npos) {
		path = path.substr(0, query_pos);
	}

	// 100-continue: acknowledge before reading the body.
	if (HeaderValue(lower_headers, lower_headers, "expect").find("100-continue") != std::string::npos) {
		static const char kContinue[] = "HTTP/1.1 100 Continue\r\n\r\n";
		SendAll(sock, kContinue, std::strlen(kContinue));
	}

	size_t content_length = 0;
	{
		const std::string cl = HeaderValue(head, lower_headers, "content-length");
		if (!cl.empty()) {
			for (char c : cl) {
				if (!std::isdigit(static_cast<unsigned char>(c))) {
					SendPlainText(sock, 400, "Bad Request", "Invalid Content-Length\n");
					return;
				}
			}
			char *end = nullptr;
			const unsigned long long parsed = std::strtoull(cl.c_str(), &end, 10);
			if (end != cl.c_str() + cl.size() || parsed > kMaxBodyBytes) {
				SendPlainText(sock, 413, "Payload Too Large", "Request body too large\n");
				return;
			}
			content_length = static_cast<size_t>(parsed);
		}
	}
	while (body.size() < content_length) {
		const int want = static_cast<int>(
		    std::min<size_t>(sizeof(chunk), content_length - body.size()));
		const int n = RecvNative(sock, chunk, want);
		if (n <= 0) return; // aborted
		body.append(chunk, static_cast<size_t>(n));
	}
	if (body.size() > content_length) {
		body.resize(content_length);
	}

	// Security: reject browser origins; optional shared-token auth.
	if (HasHeader(lower_headers, "origin")) {
		SendPlainText(sock, 403, "Forbidden", "Forbidden\n");
		return;
	}
	const char *token_env = std::getenv("OBV_MCP_TOKEN");
	if (token_env && token_env[0] != '\0') {
		const std::string expected = std::string("Bearer ") + token_env;
		if (HeaderValue(head, lower_headers, "authorization") != expected) {
			SendPlainText(sock, 401, "Unauthorized", "Unauthorized\n");
			return;
		}
	}

	// Routing: only POST /mcp (or /mcp/) is served.
	const bool is_mcp_path = (path == "/mcp" || path == "/mcp/");
	if (!is_mcp_path) {
		SendPlainText(sock, 404, "Not Found", "Not Found\n");
		return;
	}
	if (method != "POST") {
		SendPlainText(sock, 405, "Method Not Allowed", "Method Not Allowed\n",
		              "Allow: POST\r\n");
		return;
	}

	std::string response_body;
	int http_status = 200;
	bool is_notification = false;
	HandleJsonRpc(body, bridge_, response_body, http_status, is_notification);

	const std::string response = is_notification
	    ? BuildHttpResponse(202, "Accepted", nullptr, std::string())
	    : BuildHttpResponse(http_status, "OK", "application/json", response_body);
	SendAll(sock, response.data(), response.size());
}