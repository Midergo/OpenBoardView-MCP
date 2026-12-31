#!/usr/bin/env python3
"""Smoke test for the OpenBoardView MCP server (Streamable HTTP).

Usage:
    python mcp_smoke_test.py [URL] [EXPECTED_BOARD_SUBSTRING]

Defaults:
    URL                     http://127.0.0.1:8737/mcp
    EXPECTED_BOARD_SUBSTRING  Lenovo_T420.brd

Standard library only. Exits 0 only when every check passes.
"""

import json
import sys
import time
import urllib.error
import urllib.request

URL = sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:8737/mcp"
EXPECTED_BOARD = sys.argv[2] if len(sys.argv) > 2 else "Lenovo_T420.brd"

ACCEPT = "application/json, text/event-stream"

_req_counter = [1]
_passed = 0
_failures = []


def next_id():
    rid = _req_counter[0]
    _req_counter[0] += 1
    return rid


def send(payload, extra_headers=None):
    """POST a JSON payload to the MCP endpoint; return (status, body_text)."""
    data = json.dumps(payload).encode("utf-8")
    headers = {"Content-Type": "application/json", "Accept": ACCEPT}
    if extra_headers:
        headers.update(extra_headers)
    req = urllib.request.Request(URL, data=data, headers=headers, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=30) as resp:
            return resp.status, resp.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as err:
        try:
            body = err.read().decode("utf-8", "replace")
        except Exception:
            body = ""
        return err.code, body


def rpc(method, params, req_id=None, extra_headers=None):
    """Send a JSON-RPC request; ids come from the mutable counter [1]."""
    if req_id is None:
        req_id = next_id()
    payload = {"jsonrpc": "2.0", "id": req_id, "method": method, "params": params}
    return send(payload, extra_headers)


def check(cond, msg):
    """Record one assertion; print PASS/FAIL."""
    global _passed
    if cond:
        _passed += 1
        print("PASS: %s" % msg)
    else:
        _failures.append(msg)
        print("FAIL: %s" % msg)
    return bool(cond)


def parse_response(body):
    """Parse a JSON-RPC response body (plain JSON or SSE data: framing)."""
    text = (body or "").strip()
    if not text:
        return None
    try:
        return json.loads(text)
    except ValueError:
        pass
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("data:"):
            try:
                obj = json.loads(line[5:].strip())
            except ValueError:
                continue
            if isinstance(obj, dict):
                return obj
    return None


def call_tool(name, args, req_id=None):
    """tools/call helper: asserts HTTP 200 and returns the result object."""
    status, body = rpc("tools/call", {"name": name, "arguments": args}, req_id)
    check(status == 200, "tools/call '%s' -> HTTP 200" % name)
    data = parse_response(body)
    result = data.get("result") if isinstance(data, dict) else None
    if not isinstance(result, dict):
        check(False, "tools/call '%s' returned a JSON-RPC result object" % name)
        return {}
    return result


def tool_json(result):
    """If isError is not True, parse result['content'][0]['text'] as JSON."""
    if not isinstance(result, dict) or result.get("isError") is True:
        return None
    try:
        text = result["content"][0]["text"]
    except (KeyError, IndexError, TypeError):
        return None
    try:
        return json.loads(text)
    except ValueError:
        return None


def tool_text(result):
    try:
        return result["content"][0]["text"]
    except (KeyError, IndexError, TypeError):
        return ""


def get_num(obj, key):
    val = obj.get(key) if isinstance(obj, dict) else None
    if isinstance(val, bool) or not isinstance(val, (int, float)):
        return None
    return val


def main():
    print("OpenBoardView MCP smoke test")
    print("URL: %s" % URL)
    print("Expected board substring: %s" % EXPECTED_BOARD)
    print("-" * 60)
    start = time.time()

    # 1. initialize
    status, body = rpc("initialize", {
        "protocolVersion": "2025-06-18",
        "capabilities": {},
        "clientInfo": {"name": "smoke-test", "version": "1.0"},
    }, next_id())
    check(status == 200, "initialize -> HTTP 200")
    result = (parse_response(body) or {}).get("result")
    check(isinstance(result, dict), "initialize returned a result object")
    if isinstance(result, dict):
        info = result.get("serverInfo") or {}
        check(info.get("name") == "openboardview",
              "serverInfo.name == 'openboardview'")
        check(result.get("protocolVersion") == "2025-06-18",
              "protocolVersion == '2025-06-18'")
        instr = result.get("instructions")
        check(isinstance(instr, str) and len(instr) > 0,
              "instructions is a non-empty string")
        caps = result.get("capabilities")
        check(isinstance(caps, dict) and "tools" in caps,
              "capabilities.tools exists")

    # 2. notifications/initialized
    status, body = send({"jsonrpc": "2.0", "method": "notifications/initialized"})
    check(status == 202, "notifications/initialized -> HTTP 202")
    check(body.strip() == "", "notifications/initialized -> empty body")

    # 3. ping
    status, body = rpc("ping", {}, next_id())
    result = (parse_response(body) or {}).get("result")
    check(result == {}, "ping result == {}")

    # 4. tools/list
    status, body = rpc("tools/list", {}, next_id())
    result = (parse_response(body) or {}).get("result")
    tools = result.get("tools") if isinstance(result, dict) else None
    check(isinstance(tools, list), "tools/list returned a tools list")
    if isinstance(tools, list):
        names = [t.get("name") for t in tools if isinstance(t, dict)]
        for expected in ("get_context", "get_selection", "search_parts",
                         "search_nets", "get_part", "get_net", "get_pin",
                         "get_annotations", "get_part_neighborhood",
                         "get_parts_batch", "get_nets_batch",
                         "focus_part", "focus_net",
                         "highlight_elements", "clear_highlights"):
            check(expected in names, "tools/list includes '%s'" % expected)
        for t in tools:
            if not isinstance(t, dict):
                check(False, "every tool entry is an object")
                continue
            schema = t.get("inputSchema")
            ok = ("name" in t and "description" in t
                  and isinstance(schema, dict) and schema.get("type") == "object")
            check(ok, "tool '%s' has name, description, inputSchema.type == 'object'"
                  % t.get("name"))

    # 5. unknown method -> JSON-RPC error -32601
    status, body = rpc("server/discover", {}, next_id())
    error = (parse_response(body) or {}).get("error")
    check(isinstance(error, dict) and error.get("code") == -32601,
          "server/discover -> JSON-RPC error code -32601")

    # 7. get_context
    result = call_tool("get_context", {}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "get_context: content[0].text parses as JSON")
    if parsed is not None:
        board = parsed.get("board") or {}
        check(board.get("loaded") is True, "get_context: board.loaded == True")
        check(EXPECTED_BOARD in (board.get("path") or ""),
              "get_context: board.path contains '%s'" % EXPECTED_BOARD)
        check(board.get("pins") == 4, "get_context: board.pins == 4")
        check(board.get("nets") == 3, "get_context: board.nets == 3")
        parts = get_num(board, "parts")
        check(parts is not None and parts >= 2, "get_context: board.parts >= 2")
        check(board.get("active_side") in ("top", "bottom"),
              "get_context: board.active_side in ('top', 'bottom')")
        sel = parsed.get("selection") or {}
        check(sel.get("selected_pin") is None,
              "get_context: selection.selected_pin is None")
        check(sel.get("highlighted_parts_count") == 0,
              "get_context: highlighted_parts_count == 0")
        check(sel.get("highlighted_pins_count") == 0,
              "get_context: highlighted_pins_count == 0")
        raw = tool_text(result)
        check(len(raw) < 4000,
              "get_context: raw text length < 4000 (got %d)" % len(raw))

    # 8. get_selection
    result = call_tool("get_selection", {}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "get_selection: content[0].text parses as JSON")
    if parsed is not None:
        check(parsed.get("board_loaded") is True,
              "get_selection: board_loaded == True")
        check(EXPECTED_BOARD in (parsed.get("board_path") or ""),
              "get_selection: board_path contains '%s'" % EXPECTED_BOARD)
        check(parsed.get("selected_pin") is None,
              "get_selection: selected_pin is None")

    # 9. search_parts "U" limit 5
    result = call_tool("search_parts", {"query": "U", "limit": 5}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "search_parts(U): content[0].text parses as JSON")
    if parsed is not None:
        total = get_num(parsed, "total")
        check(total is not None and total >= 1, "search_parts(U): total >= 1")
        results = parsed.get("results") or []
        refdes = [r.get("refdes") for r in results if isinstance(r, dict)]
        check("U1" in refdes, "search_parts(U): results include 'U1'")
        fields = ("refdes", "refdes_class", "mfgcode", "population",
                  "has_alternates", "pin_count", "mount_type", "component_type",
                  "side")
        check(bool(results) and all(
                isinstance(r, dict) and all(k in r for k in fields)
                for r in results),
              "search_parts(U): every result has refdes, refdes_class, mfgcode, "
              "population, has_alternates, pin_count, mount_type, "
              "component_type, side")
        check(bool(results) and all(
                r.get("population") in ("unknown", "assembled", "no_assembled")
                for r in results if isinstance(r, dict)),
              "search_parts(U): population is unknown/assembled/no_assembled")
        u1_res = next((r for r in results
                       if isinstance(r, dict) and r.get("refdes") == "U1"), None)
        check(u1_res is not None and u1_res.get("refdes_class") == "ic",
              "search_parts(U): U1 has refdes_class == 'ic'")

    # 10. search_parts "u1" (case-insensitive)
    result = call_tool("search_parts", {"query": "u1"}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "search_parts(u1): content[0].text parses as JSON")
    if parsed is not None:
        refdes = [r.get("refdes") for r in (parsed.get("results") or [])
                  if isinstance(r, dict)]
        check(any(str(x).upper() == "U1" for x in refdes),
              "search_parts(u1): case-insensitive match includes 'U1'")

    # 11. search_nets "VCC" limit 5
    result = call_tool("search_nets", {"query": "VCC", "limit": 5}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "search_nets(VCC): content[0].text parses as JSON")
    if parsed is not None:
        results = parsed.get("results") or []
        vcc = next((r for r in results
                    if isinstance(r, dict) and r.get("name") == "VCC"), None)
        check(vcc is not None, "search_nets(VCC): results include net 'VCC'")
        if vcc is not None:
            check(vcc.get("is_ground") is False,
                  "search_nets(VCC): is_ground == False")
            check(vcc.get("pin_count") == 2,
                  "search_nets(VCC): pin_count == 2")

    # 12. get_part U1
    result = call_tool("get_part", {"refdes": "U1"}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "get_part(U1): content[0].text parses as JSON")
    if parsed is not None:
        check(parsed.get("found") is True, "get_part(U1): found == True")
        check(parsed.get("refdes") == "U1", "get_part(U1): refdes == 'U1'")
        check(parsed.get("pin_count") == 2, "get_part(U1): pin_count == 2")
        check(parsed.get("population") in ("unknown", "assembled", "no_assembled"),
              "get_part(U1): population is unknown/assembled/no_assembled")
        pos = parsed.get("position_mm")
        check(isinstance(pos, list) and len(pos) == 2,
              "get_part(U1): position_mm is a 2-element list")
        bbox = parsed.get("bbox_mm")
        check(isinstance(bbox, list) and len(bbox) in (0, 4),
              "get_part(U1): bbox_mm is [] or a 4-element list")
        alternates = parsed.get("alternates")
        check(isinstance(alternates, list),
              "get_part(U1): alternates is a list")
        if isinstance(alternates, list) and alternates:
            alt = alternates[0]
            check(isinstance(alt, dict) and all(
                    k in alt for k in ("refdes", "side", "population", "mfgcode",
                                       "overlap", "shared_nets", "relation")),
                  "get_part(U1): alternate has refdes/side/population/mfgcode/"
                  "overlap/shared_nets/relation")
        check(parsed.get("returned") == 2, "get_part(U1): returned == 2")
        check(parsed.get("has_more") is False, "get_part(U1): has_more == False")
        pins = parsed.get("pins") or []
        check(len(pins) == 2, "get_part(U1): pins length == 2")
        if pins and isinstance(pins[0], dict):
            check(all(k in pins[0] for k in ("pin", "number", "net", "type")),
                  "get_part(U1): first pin has pin, number, net, type")
        nets = parsed.get("nets") or []
        check("VCC" in nets and "GND" in nets,
              "get_part(U1): nets include 'VCC' and 'GND'")
        hint = parsed.get("refdes_hint")
        check(isinstance(hint, dict) and hint.get("prefix") == "U"
              and hint.get("class") == "ic"
              and hint.get("unknown") is not True
              and isinstance(hint.get("label"), str) and hint.get("label"),
              "get_part(U1): refdes_hint has prefix 'U' and class 'ic'")

    # 12b. get_part R1 refdes hint
    result = call_tool("get_part", {"refdes": "R1"}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "get_part(R1): content[0].text parses as JSON")
    if parsed is not None:
        hint = parsed.get("refdes_hint")
        check(isinstance(hint, dict) and hint.get("prefix") == "R"
              and hint.get("class") == "resistor",
              "get_part(R1): refdes_hint has prefix 'R' and class 'resistor'")

    # 13. get_part pagination
    result = call_tool("get_part", {"refdes": "U1", "pin_offset": 0,
                                    "pin_limit": 1}, next_id())
    parsed = tool_json(result) or {}
    check(parsed.get("returned") == 1, "get_part page 1: returned == 1")
    check(parsed.get("has_more") is True, "get_part page 1: has_more == True")
    check(parsed.get("next_offset") == 1, "get_part page 1: next_offset == 1")
    result = call_tool("get_part", {"refdes": "U1", "pin_offset": 1,
                                    "pin_limit": 1}, next_id())
    parsed = tool_json(result) or {}
    check(parsed.get("returned") == 1, "get_part page 2: returned == 1")
    check(parsed.get("has_more") is False, "get_part page 2: has_more == False")
    check(parsed.get("next_offset") == 0, "get_part page 2: next_offset == 0")

    # 14. get_net vcc pagination
    result = call_tool("get_net", {"name": "vcc", "limit": 1}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "get_net(vcc): content[0].text parses as JSON")
    if parsed is not None:
        check(parsed.get("found") is True, "get_net(vcc): found == True")
        check(parsed.get("name") == "VCC", "get_net(vcc): name == 'VCC'")
        check(parsed.get("pin_count") == 2, "get_net(vcc): pin_count == 2")
        check(parsed.get("returned") == 1, "get_net(vcc) page 1: returned == 1")
        check(parsed.get("has_more") is True, "get_net(vcc) page 1: has_more == True")
        check(parsed.get("next_offset") == 1, "get_net(vcc) page 1: next_offset == 1")
        pins = parsed.get("pins") or []
        if pins and isinstance(pins[0], dict):
            check(all(k in pins[0] for k in ("part", "pin", "number", "type")),
                  "get_net(vcc): pins[0] has part, pin, number, type")
        else:
            check(False, "get_net(vcc): pins[0] has part, pin, number, type")
    result = call_tool("get_net", {"name": "vcc", "limit": 1, "offset": 1},
                       next_id())
    parsed = tool_json(result) or {}
    check(parsed.get("returned") == 1, "get_net(vcc) page 2: returned == 1")
    check(parsed.get("has_more") is False, "get_net(vcc) page 2: has_more == False")

    # 15. get_pin U1 pin 1
    result = call_tool("get_pin", {"refdes": "U1", "pin": "1"}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "get_pin(U1/1): content[0].text parses as JSON")
    if parsed is not None:
        check(parsed.get("found") is True, "get_pin: found == True")
        check(parsed.get("part") == "U1", "get_pin: part == 'U1'")
        check(parsed.get("pin") == "1", "get_pin: pin == '1'")
        check(parsed.get("net") == "VCC", "get_pin: net == 'VCC'")
        check(parsed.get("pin_type") == "component",
              "get_pin: pin_type == 'component'")
        check(parsed.get("side") == "top", "get_pin: side == 'top'")
        check(parsed.get("population") in ("unknown", "assembled", "no_assembled"),
              "get_pin: population is unknown/assembled/no_assembled")
        pos = parsed.get("position_mm")
        ok_pos = (isinstance(pos, list) and len(pos) == 2
                  and all(isinstance(v, (int, float))
                          and not isinstance(v, bool) for v in pos)
                  and abs(pos[0] - 25.4) < 0.01 and abs(pos[1] - 25.4) < 0.01)
        check(ok_pos, "get_pin: position_mm ~= [25.4, 25.4]")
        check(parsed.get("net_pin_count") == 2, "get_pin: net_pin_count == 2")
        sample = parsed.get("net_sample") or []
        check(len(sample) == 1 and isinstance(sample[0], dict)
              and sample[0].get("part") == "R1",
              "get_pin: net_sample length 1 with part 'R1'")
        hint = parsed.get("part_refdes_hint")
        check(isinstance(hint, dict) and hint.get("prefix") == "U"
              and hint.get("class") == "ic",
              "get_pin: part_refdes_hint has prefix 'U' and class 'ic'")

    # 16. get_annotations
    result = call_tool("get_annotations", {}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "get_annotations: content[0].text parses as JSON")
    if parsed is not None:
        check(parsed.get("total") == 0, "get_annotations: total == 0")
        check(parsed.get("count") == 0, "get_annotations: count == 0")
        check(parsed.get("items") == [], "get_annotations: items == []")

    # 16b. get_part_neighborhood U1
    result = call_tool("get_part_neighborhood", {"refdes": "U1"}, next_id())
    parsed = tool_json(result)
    check(parsed is not None, "get_part_neighborhood(U1): parses as JSON")
    if parsed is not None:
        check(parsed.get("found") is True,
              "get_part_neighborhood(U1): found == True")
        small_nets = parsed.get("small_nets") or []
        vcc_sn = next((n for n in small_nets
                       if isinstance(n, dict) and n.get("net") == "VCC"), None)
        check(vcc_sn is not None,
              "get_part_neighborhood(U1): small_nets includes 'VCC'")
        if vcc_sn is not None:
            nbs = vcc_sn.get("neighbors") or []
            r1_nb = next((nb for nb in nbs
                          if isinstance(nb, dict) and nb.get("refdes") == "R1"), None)
            check(r1_nb is not None and r1_nb.get("refdes_class") == "resistor",
                  "get_part_neighborhood(U1): VCC neighbor includes R1 (resistor)")

    # 16c. get_parts_batch & get_nets_batch
    result = call_tool("get_parts_batch", {"refdes_list": ["U1", "R1", "NOPE"]},
                       next_id())
    parsed = tool_json(result)
    check(parsed is not None and parsed.get("count") == 3,
          "get_parts_batch: returns 3 items (including missing)")
    result = call_tool("get_nets_batch", {"names": ["VCC", "NOPE"]}, next_id())
    parsed = tool_json(result)
    check(parsed is not None and parsed.get("count") == 2,
          "get_nets_batch: returns 2 items (including missing)")

    # 16d. highlight_elements & clear_highlights
    result = call_tool("highlight_elements", {
        "parts": [{"refdes": "U1", "role": "target", "label": "Test IC"},
                  {"refdes": "NOPE", "role": "fault"}],
        "nets": [{"name": "VCC", "role": "power"}],
        "focus_first": False,
    }, next_id())
    parsed = tool_json(result)
    check(parsed is not None and parsed.get("ok") is True,
          "highlight_elements: ok == True")
    if parsed is not None:
        check(parsed.get("applied_parts") == 1,
              "highlight_elements: applied_parts == 1")
        check(parsed.get("applied_nets") == 1,
              "highlight_elements: applied_nets == 1")
        check("NOPE" in (parsed.get("not_found") or []),
              "highlight_elements: not_found includes 'NOPE'")
    result = call_tool("clear_highlights", {}, next_id())
    parsed = tool_json(result)
    check(parsed is not None and parsed.get("ok") is True,
          "clear_highlights: ok == True")

    # 17. tool error cases
    result = call_tool("does_not_exist", {}, next_id())
    check(result.get("isError") is True,
          "call_tool('does_not_exist') -> isError == True")
    result = call_tool("search_parts", {}, next_id())
    check(result.get("isError") is True,
          "call_tool('search_parts', {}) -> isError == True")
    check("Missing required argument" in tool_text(result),
          "search_parts missing-arg error text contains 'Missing required argument'")
    result = call_tool("get_part", {"refdes": "NOPE"}, next_id())
    check(result.get("isError") is True,
          "call_tool('get_part', NOPE) -> isError == True")
    check("Part not found" in tool_text(result),
          "get_part error text contains 'Part not found'")
    result = call_tool("get_net", {"name": "NOPE"}, next_id())
    check(result.get("isError") is True,
          "call_tool('get_net', NOPE) -> isError == True")
    check("Net not found" in tool_text(result),
          "get_net error text contains 'Net not found'")

    # 18. HTTP security
    req = urllib.request.Request(URL, method="GET")
    req.add_header("Accept", ACCEPT)
    try:
        with urllib.request.urlopen(req, timeout=30) as resp:
            status = resp.status
    except urllib.error.HTTPError as err:
        status = err.code
    except Exception:
        status = 0
    check(status == 405, "raw GET -> HTTP 405 (got %s)" % status)
    status, body = send({"jsonrpc": "2.0", "id": 99, "method": "ping"},
                        extra_headers={"Origin": "http://example.com"})
    check(status == 403, "POST with foreign Origin -> HTTP 403 (got %s)" % status)

    elapsed = time.time() - start
    total = _passed + len(_failures)
    print("-" * 60)
    print("Finished in %.2fs" % elapsed)
    print("RESULT: %d passed, %d failed (of %d checks)"
          % (_passed, len(_failures), total))
    if _failures:
        print("Failed checks:")
        for msg in _failures:
            print("  - %s" % msg)
        sys.exit(1)
    print("ALL MCP SMOKE TESTS PASSED")
    sys.exit(0)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(130)
    except Exception as exc:  # unexpected transport-level failure
        print("FATAL: %s" % exc)
        sys.exit(2)