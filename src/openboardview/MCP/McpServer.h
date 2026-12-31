#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

class McpBridge;

// Local read-only MCP server bound to 127.0.0.1 (Streamable HTTP, POST /mcp).
// Supports the classic MCP handshake: initialize, notifications/initialized,
// ping, tools/list and tools/call. Runs on its own thread and never touches UI.
class McpServer {
  public:
	McpServer();
	~McpServer();
	McpServer(const McpServer &)            = delete;
	McpServer &operator=(const McpServer &) = delete;

	// Starts/stops/restarts the listener when the desired configuration changes.
	void Configure(bool enabled, int port, McpBridge *bridge);
	void Shutdown();

	bool IsRunning() const { return running_.load(); }
	int Port() const { return port_ > 0 ? port_ : desired_port_; }
	const std::string &LastError() const { return last_error_; }
	static const int kDefaultPort = 8737;

  private:
	void Start(int port, McpBridge *bridge);
	void Stop();
	void AcceptLoop();
	void HandleClient(intptr_t client_socket);

	std::atomic<bool> running_{false};
	std::atomic<bool> stop_{false};
	bool enabled_         = false;
	int desired_port_     = 0;
	int port_             = 0;
	std::atomic<intptr_t> listen_socket_{-1};
	std::thread thread_;
	McpBridge *bridge_ = nullptr;
	std::string last_error_;
};