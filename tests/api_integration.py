#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""End-to-end API, persistence, snapshot and invalid-input integration tests.

Run from the project root:
  python tests/api_integration.py --server build/citywire_server.exe --port 18091 --config config.ini
Or against an already running local server:
  python tests/api_integration.py --base-url http://127.0.0.1:8090
No third-party Python packages are required.
"""
import argparse
import http.client
import json
import os
import re
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CHECKS = []
FAILURES = []
SKIPS = []


def check(cond, name, detail=""):
    CHECKS.append(name)
    if cond:
        print("PASS  " + name)
    else:
        FAILURES.append(name + ((" :: " + detail) if detail else ""))
        print("FAIL  " + name + ((" :: " + detail) if detail else ""))
    return bool(cond)


def section(title):
    print("\n--- " + title + " ---")


class Client:
    def __init__(self, base):
        self.base = base.rstrip("/")
        self.host = base.split("//", 1)[1].split("/", 1)[0]

    def req(self, method, path, body=None, headers=None, raw=None):
        hdr = dict(headers or {})
        if raw is not None:
            data = raw
        elif body is not None:
            data = json.dumps(body, ensure_ascii=False).encode("utf-8")
        else:
            data = None
        if data is not None and not any(k.lower() == "content-type" for k in hdr):
            hdr["Content-Type"] = "application/json"
        req = urllib.request.Request(self.base + path, data=data, headers=hdr, method=method)
        try:
            with urllib.request.urlopen(req, timeout=12) as resp:
                text = resp.read().decode("utf-8", "replace")
                code = resp.status
        except urllib.error.HTTPError as e:
            code = e.code
            text = e.read().decode("utf-8", "replace")
        try:
            parsed = json.loads(text)
        except Exception:
            parsed = None
        return code, parsed, text

    def raw_host(self, method, path, host_value):
        host, port = self.host.rsplit(":", 1)
        conn = http.client.HTTPConnection(host, int(port), timeout=10)
        conn.request(method, path, headers={"Host": host_value})
        resp = conn.getresponse()
        data = resp.read().decode("utf-8", "replace")
        status = resp.status
        conn.close()
        return status, data


def wait_health(client, timeout=25):
    deadline = time.time() + timeout
    last = ""
    while time.time() < deadline:
        try:
            code, data, text = client.req("GET", "/api/health")
            if code == 200 and data and data.get("ok"):
                return True
            last = str(code) + " " + text[:160]
        except Exception as e:
            last = str(e)
        time.sleep(0.25)
    print("health wait failed: " + last)
    return False


def start_server(server_exe, port, config):
    args = [str(server_exe), "--no-browser", "--port", str(port), "--config", str(config)]
    log_path = ROOT / "build" / "api_test_server.log"
    log_path.parent.mkdir(exist_ok=True)
    log = open(log_path, "ab")
    proc = subprocess.Popen(args, cwd=str(ROOT), stdout=log, stderr=subprocess.STDOUT)
    client = Client("http://127.0.0.1:%d" % port)
    if not wait_health(client):
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except Exception:
            proc.kill()
        raise RuntimeError("server did not become healthy on port %d (see build/api_test_server.log)" % port)
    return proc, client, log


def stop_server(proc, log):
    if proc is not None:
        try:
            proc.terminate()
            proc.wait(timeout=6)
        except Exception:
            try:
                proc.kill()
            except Exception:
                pass
    try:
        log.close()
    except Exception:
        pass


def result_equals(a, b):
    return abs(float(a) - float(b)) < 0.005


def validate_result_schema(res, label):
    required = ["algorithm", "algorithm_label", "city_count", "road_count", "connected", "component_count", "selected_count", "total_cost", "elapsed_ns", "elapsed_ms", "operation_count", "comparison_count", "metrics", "result_kind", "message", "graph_fingerprint", "vertex_component", "components", "selected_edges", "cities", "roads", "steps"]
    check(all(k in res for k in required), label + ": result has all required fields")
    steps = res["steps"]
    check(len(steps) > 0, label + ": C backend generated steps")
    check([s["seq"] for s in steps] == list(range(1, len(steps) + 1)), label + ": step seq is 1..N")
    check(steps[-1]["type"] == "finish", label + ": last step is finish")
    check(result_equals(steps[-1]["cumulative_cost"], res["total_cost"]), label + ": final cumulative equals total cost")
    check(all(s["reason"] for s in steps), label + ": every step has a reason")
    check(all(len(s["comp_labels"]) == res["city_count"] for s in steps), label + ": every step carries component labels")
    check(res["selected_count"] == len(res["selected_edges"]), label + ": selected count matches selected_edges")
    check(res["selected_count"] == res["city_count"] - res["component_count"] if res["city_count"] > 0 else res["selected_count"] == 0, label + ": forest/tree edge count is V-C")
    check([e["order"] for e in res["selected_edges"]] == list(range(1, res["selected_count"] + 1)), label + ": selection order is 1..k")
    check(sum(float(c["total_cost"]) for c in res["components"]) <= res["total_cost"] + 0.01, label + ": component costs are consistent with total")
    for s in steps:
        if s["type"] in ("accept", "reject", "relax", "discard"):
            check(s["edge_index"] is not None, label + ": edge event has an edge")
            break
    for e in res["selected_edges"]:
        check(e["cost"] > 0 and e["u_name"] and e["v_name"], label + ": selected edge carries endpoint/cost snapshot")
        break


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", default=str(ROOT / "build" / "citywire_server.exe"))
    parser.add_argument("--port", type=int, default=18091)
    parser.add_argument("--config", default=str(ROOT / "config.ini"))
    parser.add_argument("--base-url")
    args = parser.parse_args()

    proc = None
    log = None
    client = None
    spawned = False
    if args.base_url:
        client = Client(args.base_url)
        if not wait_health(client):
            print("FAIL: external server is not healthy")
            return 2
    else:
        # choose a free local port when the requested port is occupied
        port = args.port
        s = socket.socket()
        try:
            s.bind(("127.0.0.1", port))
        except OSError:
            s.close()
            s = socket.socket()
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        s.close()
        proc, client, log = start_server(args.server, port, args.config)
        spawned = True
        print("spawned server on port %d (pid %d)" % (port, proc.pid))

    try:
        section("0. health, reset and initial sample graph")
        code, h, _ = client.req("GET", "/api/health")
        check(code == 200 and h and h.get("ok") and h["database"]["connected"], "health reports connected MySQL")
        check(code == 200 and h["database"].get("schema_ok") is True, "health confirms 5 business tables")
        code, reset, _ = client.req("POST", "/api/admin/reset", {"confirm": "RESET"})
        check(code == 200 and reset["counts"] == {"cities": 12, "roads": 25, "runs": 0}, "admin reset restores 12 cities/25 roads/0 runs")
        code, graph, _ = client.req("GET", "/api/graph")
        check(code == 200 and len(graph["cities"]) == 12 and len(graph["roads"]) == 25, "graph returns 12 cities and 25 roads")
        check(graph["stats"]["connected"] is True and graph["stats"]["component_count"] == 1, "C backend reports connected sample graph")
        check(len(graph["stats"]["fingerprint"]) == 16, "graph fingerprint is a 16-char hex value")
        check(all(r["city_a_id"] < r["city_b_id"] for r in graph["roads"]), "all road endpoints are normalized a<b")
        cities_by_code = {c["code"]: c for c in graph["cities"]}
        jni = cities_by_code["JNI"]
        check(jni["name"] == "济南" and len(jni["description"]) > 0, "seeded city carries code/name/coords/description")

        section("1. city validation and CRUD")
        code, j, _ = client.req("POST", "/api/cities", {"code": "TST", "name": "   ", "x": 10, "y": 10})
        check(code == 400 and j["error"]["field"] == "name", "blank city name rejected with field")
        code, j, _ = client.req("POST", "/api/cities", {"code": "TST", "name": "测试城", "x": 1001, "y": 10})
        check(code == 400 and j["error"]["field"] == "x", "out-of-range coordinate rejected")
        code, j, _ = client.req("POST", "/api/cities", {"code": "TST", "name": "测试城", "x": "not-a-number", "y": 10})
        check(code == 400 and j["error"]["field"] == "x", "string coordinate rejected")
        code, j, _ = client.req("POST", "/api/cities", raw='{"code":"NAN1","name":"NaN城","x":NaN,"y":10}'.encode("utf-8"), headers={"Content-Type": "application/json"})
        check(code == 400 and j["error"]["code"] == "INVALID_JSON", "non-finite JSON literal rejected by strict parser")
        code, j, _ = client.req("POST", "/api/cities", {"code": "JNI", "name": "重复城", "x": 10, "y": 10})
        check(code == 409 and j["error"]["code"] == "CITY_EXISTS", "duplicate city code rejected with 409")
        code, j, _ = client.req("POST", "/api/cities", {"code": "TST", "name": "测试城", "x": 600, "y": 500, "description": "API 集成测试临时节点"})
        check(code == 201 and isinstance(j.get("id"), int), "valid city created: 201 with id")
        tst_id = j["id"]
        code, j, _ = client.req("GET", "/api/cities/%d" % tst_id)
        check(code == 200 and j["city"]["code"] == "TST" and j["city"]["description"] == "API 集成测试临时节点", "GET single city returns stored fields")
        code, j, _ = client.req("PATCH", "/api/cities/%d/position" % tst_id, {"x": 610.5, "y": 480.25})
        check(code == 200, "PATCH city position succeeds")
        code, j, _ = client.req("GET", "/api/cities/%d" % tst_id)
        check(j["city"]["x"] == 610.5 and j["city"]["y"] == 480.25, "patched coordinates persisted")
        code, j, _ = client.req("PUT", "/api/cities/%d" % tst_id, {"code": "TST", "name": "测试城", "x": 611, "y": 481, "description": "编辑后的临时说明"})
        check(code == 200, "PUT city update succeeds")
        code, j, _ = client.req("GET", "/api/cities/%d" % tst_id)
        check(j["city"]["description"] == "编辑后的临时说明" and j["city"]["x"] == 611, "updated city fields persisted")
        code, j, _ = client.req("DELETE", "/api/cities/999999")
        check(code == 404 and j["error"]["code"] == "CITY_NOT_FOUND", "delete missing city returns 404")

        section("2. road validation and CRUD")
        code, j, _ = client.req("POST", "/api/roads", {"city_a_id": tst_id, "city_b_id": tst_id, "cost": 5, "note": ""})
        check(code == 400 and j["error"]["field"] == "endpoints", "self-loop road rejected")
        code, j, _ = client.req("POST", "/api/roads", {"city_a_id": tst_id, "city_b_id": jni["id"], "cost": 0, "note": ""})
        check(code == 400 and j["error"]["field"] == "cost", "zero-cost road rejected")
        code, j, _ = client.req("POST", "/api/roads", {"city_a_id": tst_id, "city_b_id": jni["id"], "cost": "1", "note": ""})
        check(code == 400 and j["error"]["field"] == "cost", "string cost rejected")
        code, j, _ = client.req("POST", "/api/roads", {"city_a_id": tst_id, "city_b_id": 999999, "cost": 5, "note": ""})
        check(code == 400 and j["error"]["code"] == "CITY_NOT_FOUND", "road with missing city rejected as 400")
        code, j, _ = client.req("POST", "/api/roads", {"city_a_id": tst_id, "city_b_id": jni["id"], "cost": 17.5, "note": "测试接线"})
        check(code == 201 and isinstance(j.get("id"), int), "valid road created: 201 with id")
        road_id = j["id"]
        code, j, _ = client.req("POST", "/api/roads", {"city_a_id": jni["id"], "city_b_id": tst_id, "cost": 18, "note": "反向重复"})
        check(code == 409 and j["error"]["code"] == "ROAD_EXISTS", "reversed duplicate unordered pair rejected with 409")
        code, j, _ = client.req("PUT", "/api/roads/%d" % road_id, {"city_a_id": tst_id, "city_b_id": jni["id"], "cost": 17.5, "note": "更新备注"})
        check(code == 200, "PUT road update succeeds")
        code, j, _ = client.req("GET", "/api/roads/%d" % road_id)
        check(j["road"]["note"] == "更新备注" and j["road"]["cost"] == 17.5, "road update persisted")
        code, j, _ = client.req("DELETE", "/api/roads/999999")
        check(code == 404 and j["error"]["code"] == "ROAD_NOT_FOUND", "delete missing road returns 404")

        section("3. transport / API error contract")
        code, j, _ = client.req("PATCH", "/api/cities", {"x": 1})
        check(code == 405 and j["error"]["code"] == "METHOD_NOT_ALLOWED", "wrong method returns 405 unified JSON")
        code, j, _ = client.req("GET", "/api/does-not-exist")
        check(code == 404 and j["error"]["code"] == "NOT_FOUND", "unknown API returns 404 unified JSON")
        code, j, _ = client.req("POST", "/api/cities", raw=b'{"code":"BAD","name":"NoJson"}', headers={"Content-Type": "text/plain"})
        check(code == 415 and j["error"]["code"] == "UNSUPPORTED_MEDIA_TYPE", "non-JSON content-type rejected with 415")
        code, j, _ = client.req("POST", "/api/cities", raw=b"{" + b"x" * 70000 + b"}", headers={"Content-Type": "application/json"})
        check(code == 413 and j["error"]["code"] == "PAYLOAD_TOO_LARGE", "oversized body rejected with 413")
        code, j, _ = client.req("GET", "/api/health", headers={"Origin": "http://evil.example"})
        check(code == 403 and j["error"]["code"] == "FORBIDDEN_ORIGIN", "non-local Origin rejected")
        status, _ = client.raw_host("GET", "/api/health", "evil.example")
        check(status == 403, "non-local Host header rejected")
        for bad_path in ["/../config.ini", "/%2e%2e/config.ini", "/assets/../config.ini"]:
            code, _, text = client.req("GET", bad_path)
            check(code == 404 and "password" not in text.lower(), "static traversal blocked: " + bad_path)
        code, _, html = client.req("GET", "/")
        check(code == 200 and "城市通信网络布线优化系统" in html and "script" in html, "root serves Chinese SPA shell")

        section("4. optimization, steps and metrics")
        code, opt, _ = client.req("POST", "/api/optimize", {"algorithm": "both", "start_city_id": jni["id"]})
        check(code == 200 and opt.get("ok") and len(opt["runs"]) == 2, "optimize both returns two persisted runs")
        kr = next(r for r in opt["runs"] if r["result"]["algorithm"] == "kruskal")
        pr = next(r for r in opt["runs"] if r["result"]["algorithm"] == "prim")
        rk, rp = kr["result"], pr["result"]
        check(rk["city_count"] == 13 and rk["road_count"] == 26, "run snapshot includes new city/road (13/26)")
        check(rk["connected"] is True and rp["connected"] is True, "both algorithms report connected modified graph")
        check(rk["selected_count"] == 12 and rp["selected_count"] == 12, "both algorithms select V-1 = 12 edges")
        check(result_equals(rk["total_cost"], 353.5) and result_equals(rp["total_cost"], 353.5), "both algorithms reach expected 353.50 cost")
        check(result_equals(rk["total_cost"], rp["total_cost"]), "Kruskal and Prim total cost agree on same graph")
        check(rk["graph_fingerprint"] == rp["graph_fingerprint"], "both runs share graph fingerprint")
        validate_result_schema(rk, "Kruskal(13 nodes)")
        validate_result_schema(rp, "Prim(13 nodes)")
        check(rp["start_city_id"] == jni["id"] and rp["start_city_name"] == "济南", "Prim honors requested start city")
        check(rk["start_city_id"] is None and rk["start_index"] is None, "Kruskal has no start city in result")
        check(rk["message"].startswith("网络连通"), "connected run message explains MST")
        check(rk["steps"][-1]["accepted_count"] == 12, "Kruskal final accepted count is 12")
        check(rp["steps"][-1]["accepted_count"] == 12, "Prim final accepted count is 12")
        check(rk["operation_count"] == rk["metrics"]["sort_comparisons"] + rk["metrics"]["dsu_find_calls"] + rk["metrics"]["edge_examinations"], "Kruskal operation definition holds arithmetically")
        check(rp["operation_count"] == rp["metrics"]["adjacency_scans"] + rp["metrics"]["heap_pushes"] + rp["metrics"]["heap_pops"] + rp["metrics"]["relax_successes"], "Prim operation definition holds arithmetically")
        check(rk["elapsed_ns"] > 0 and rp["elapsed_ns"] > 0, "real elapsed_ns measured for both algorithms")
        check(kr["summary"]["id"] == kr["run_id"] and kr["summary"]["total_cost"] == rk["total_cost"], "optimize response summary matches run/result")
        old_run_id = kr["run_id"]
        code, hist, _ = client.req("GET", "/api/runs?limit=100")
        check(hist["count"] == 2 and hist["runs"][0]["id"] == pr["run_id"], "history lists both runs newest first")
        code, det, _ = client.req("GET", "/api/runs/%d" % old_run_id)
        check(code == 200 and det["result"]["total_cost"] == 353.5 and det["result"]["city_count"] == 13, "run detail returns same snapshot")

        section("5. snapshot independence after deleting a city")
        code, j, _ = client.req("DELETE", "/api/cities/%d" % tst_id)
        check(code == 200 and j.get("removed_roads") == 1, "delete city removes its associated road in one transaction")
        code, graph2, _ = client.req("GET", "/api/graph")
        check(len(graph2["cities"]) == 12 and len(graph2["roads"]) == 25, "current graph back to 12/25 after cascade")
        check(all(c["code"] != "TST" for c in graph2["cities"]), "deleted city gone from current graph")
        code, det_old, _ = client.req("GET", "/api/runs/%d" % old_run_id)
        check(code == 200 and det_old["result"]["city_count"] == 13 and det_old["result"]["road_count"] == 26, "old run snapshot keeps deleted city/road")
        check(det_old["result"]["total_cost"] == 353.5 and any((e["u_name"] == "测试城" or e["v_name"] == "测试城") for e in det_old["result"]["selected_edges"]), "old selected edges still carry snapshot endpoint/cost")
        check(all("测试城" not in (c["name"] + c["description"]) for c in graph2["cities"]), "current graph no longer contains temporary city")
        code, opt2, _ = client.req("POST", "/api/optimize", {"algorithm": "both"})
        check(code == 200 and len(opt2["runs"]) == 2, "re-run after deletion adds two more runs")
        check(opt2["runs"][0]["result"]["city_count"] == 12 and result_equals(opt2["runs"][0]["result"]["total_cost"], 336.0), "new run reflects updated 12-city graph and 336.00 cost")
        code, hist2, _ = client.req("GET", "/api/runs?limit=100")
        check(hist2["count"] == 4, "all four runs retained in history")
        check(any(r["id"] == old_run_id and r["total_cost"] == 353.5 for r in hist2["runs"]), "history list still has original 353.50 snapshot metadata")

        section("6. server restart persistence")
        if spawned:
            code, before, _ = client.req("GET", "/api/graph")
            stop_server(proc, log)
            proc, log = None, None
            time.sleep(0.4)
            proc, client, log = start_server(args.server, port, args.config)
            code, after, _ = client.req("GET", "/api/graph")
            check(len(after["cities"]) == 12 and len(after["roads"]) == 25 and after["stats"]["fingerprint"] == before["stats"]["fingerprint"], "cities/roads and fingerprint survive process restart")
            code, hr, _ = client.req("GET", "/api/runs?limit=100")
            check(hr["count"] == 4 and any(r["id"] == old_run_id for r in hr["runs"]), "run history survives process restart")
            code, det3, _ = client.req("GET", "/api/runs/%d" % old_run_id)
            check(code == 200 and det3["result"]["total_cost"] == 353.5 and len(det3["result"]["steps"]) > 0, "snapshot with deleted city and all steps survives restart")
        else:
            SKIPS.append("server restart persistence (external --base-url mode)")
            print("SKIP  server restart persistence (external --base-url mode)")

        section("7. disconnected graph -> explicit minimum spanning forest")
        code, j, _ = client.req("POST", "/api/samples/load", {"kind": "disconnected", "confirm": "WRONG"})
        check(code == 400 and j["error"]["code"] == "CONFIRMATION_REQUIRED", "sample load requires correct confirm token")
        code, j, _ = client.req("POST", "/api/samples/load", {"kind": "disconnected", "confirm": "LOAD"})
        check(code == 200 and j["counts"]["cities"] == 10 and j["counts"]["roads"] == 12, "disconnected sample loaded with 10 cities/12 roads")
        code, hist3, _ = client.req("GET", "/api/runs?limit=100")
        check(hist3["count"] == 4, "sample replacement preserves old run snapshots")
        code, dg, _ = client.req("GET", "/api/graph")
        check(dg["stats"]["connected"] is False and dg["stats"]["component_count"] == 2, "backend detects two connected components")
        check(len(set(dg["stats"]["vertex_component"])) == 2, "backend labels both components")
        code, det4, _ = client.req("GET", "/api/runs/%d" % old_run_id)
        check(det4["result"]["city_count"] == 13, "old 13-city snapshot untouched by sample replacement")
        code, dop, _ = client.req("POST", "/api/optimize", {"algorithm": "both"})
        check(code == 200 and len(dop["runs"]) == 2, "both algorithms run on disconnected graph")
        dk = next(r for r in dop["runs"] if r["result"]["algorithm"] == "kruskal")["result"]
        dp = next(r for r in dop["runs"] if r["result"]["algorithm"] == "prim")["result"]
        check(dk["connected"] is False and dp["connected"] is False, "disconnected results are not presented as a single MST")
        check(dk["result_kind"] == "msf" and dp["result_kind"] == "msf", "disconnected result kind is msf")
        check("不存在覆盖全部城市的单棵最小生成树" in dk["message"] and "不存在覆盖全部城市的单棵最小生成树" in dp["message"], "disconnected message includes required explicit phrase")
        check(dk["component_count"] == 2 and dp["component_count"] == 2 and dk["selected_count"] == 8 and dp["selected_count"] == 8, "both return 2 components and 8 selected forest edges")
        check(result_equals(dk["total_cost"], 244.0) and result_equals(dp["total_cost"], 244.0), "both MSF total costs are 244.00")
        check([c["total_cost"] for c in dk["components"]] == [140.0, 104.0] and [c["total_cost"] for c in dp["components"]] == [140.0, 104.0], "per-component forest costs match 140/104")
        check(dk["components"][0]["city_count"] == 6 and dk["components"][0]["edge_count"] == 5 and dk["components"][1]["city_count"] == 4 and dk["components"][1]["edge_count"] == 3, "per-component vertex/edge counts are correct")
        check(dp["steps"][-1]["accepted_count"] == 8 and dp["steps"][-1]["rejected_count"] == 4, "Prim forest step totals reconcile with 12 edges")
        check(sum(1 for s in dp["steps"] if s["type"] == "select") == 2 and sum(1 for s in dp["steps"] if s["type"] == "component_done") == 2, "Prim restarts once per component and reports each completion")
        validate_result_schema(dk, "Kruskal(MSF)")
        validate_result_schema(dp, "Prim(MSF)")
        code, hist4, _ = client.req("GET", "/api/runs?limit=100")
        check(hist4["count"] == 6, "two MSF runs are added to history")

        section("8. delete run, empty graph, clear and reset")
        code, j, _ = client.req("DELETE", "/api/runs/%d" % old_run_id)
        check(code == 200, "delete run endpoint succeeds")
        code, j, _ = client.req("GET", "/api/runs/%d" % old_run_id)
        check(code == 404 and j["error"]["code"] == "RUN_NOT_FOUND", "deleted run detail returns 404")
        code, j, _ = client.req("POST", "/api/admin/clear", {"confirm": "NOPE"})
        check(code == 400 and j["error"]["code"] == "CONFIRMATION_REQUIRED", "admin clear requires confirmation token")
        code, j, _ = client.req("POST", "/api/admin/clear", {"confirm": "CLEAR"})
        check(code == 200 and j["counts"] == {"cities": 0, "roads": 0, "runs": 0}, "admin clear empties all tables")
        code, eg, _ = client.req("GET", "/api/graph")
        check(len(eg["cities"]) == 0 and len(eg["roads"]) == 0 and eg["stats"]["city_count"] == 0 and eg["stats"]["connected"] is False, "empty graph state is valid and unambiguous")
        code, eopt, _ = client.req("POST", "/api/optimize", {"algorithm": "both"})
        check(code == 200 and len(eopt["runs"]) == 2, "empty graph optimization completes without crashing")
        ek = eopt["runs"][0]["result"]
        check(ek["result_kind"] == "empty" and ek["city_count"] == 0 and ek["selected_count"] == 0 and ek["total_cost"] == 0 and ek["component_count"] == 0, "empty graph result is kind empty with zero cost")
        check(len(eopt["runs"][1]["result"]["steps"]) > 0, "empty graph still records backend steps")
        code, rh, _ = client.req("GET", "/api/runs?limit=100")
        check(rh["count"] == 2, "empty graph runs are persisted like normal runs")
        code, j, _ = client.req("POST", "/api/admin/reset", {"confirm": "RESET"})
        check(code == 200 and j["counts"] == {"cities": 12, "roads": 25, "runs": 0}, "final reset restores clean 12/25 sample")

        section("9. no hard-coded credentials in source/report files")
        leaked = []
        env_secrets = [os.environ.get("CITYWIRE_TEST_ROOT_PASSWORD", ""), os.environ.get("CITYWIRE_DB_PASSWORD", "")]
        assign = re.compile(r"password\s*[=:]\s*['\"]?([A-Za-z0-9][A-Za-z0-9_!@#$%^&*+.-]{5,})", re.IGNORECASE)
        for p in list(ROOT.glob("src/*")) + list(ROOT.glob("include/*")) + list(ROOT.glob("*.md")) + [ROOT / "config.example.ini"]:
            if p.is_file():
                try:
                    txt = p.read_text(encoding="utf-8", errors="ignore")
                except Exception:
                    continue
                if assign.search(txt) or any(sec and sec in txt for sec in env_secrets):
                    leaked.append(str(p.relative_to(ROOT)))
        check(not leaked, "no hard-coded database password appears in source/docs/sample config", ",".join(leaked))

    except Exception as e:
        import traceback
        traceback.print_exc()
        check(False, "integration test runner completed without uncaught exception", repr(e))
    finally:
        stop_server(proc, log)

    print("\n==================================================")
    print("API INTEGRATION TESTS: %s (%d checks, %d failures, %d skipped)" % ("PASS" if not FAILURES else "FAIL", len(CHECKS), len(FAILURES), len(SKIPS)))
    if FAILURES:
        print("FAILED:")
        for f in FAILURES:
            print(" - " + f)
    print("==================================================")
    return 0 if not FAILURES else 1


if __name__ == "__main__":
    sys.exit(main())
