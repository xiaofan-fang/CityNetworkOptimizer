#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Direct MySQL audit + transactional rollback test for CityNetworkOptimizer.

Requires an already-running local server (default http://127.0.0.1:8090) and
the mysql.exe client. App credentials are read from config.ini. The optional
rollback test needs a MySQL account that can create a trigger; pass it through
the environment variable CITYWIRE_TEST_ROOT_PASSWORD (never stored in files).
"""
import argparse
import configparser
import json
import os
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RESULTS = []
FAILURES = []
SKIPS = []


def check(cond, name, detail=""):
    RESULTS.append(name)
    if cond:
        print("PASS  " + name)
    else:
        FAILURES.append(name + ((" :: " + detail) if detail else ""))
        print("FAIL  " + name + ((" :: " + detail) if detail else ""))
    return bool(cond)


def skip(name, why):
    SKIPS.append(name + ": " + why)
    print("SKIP  " + name + " (" + why + ")")


class Api:
    def __init__(self, base):
        self.base = base.rstrip("/")

    def req(self, method, path, body=None):
        data = None
        headers = {}
        if body is not None:
            data = json.dumps(body, ensure_ascii=False).encode("utf-8")
            headers["Content-Type"] = "application/json"
        req = urllib.request.Request(self.base + path, data=data, headers=headers, method=method)
        try:
            with urllib.request.urlopen(req, timeout=15) as r:
                txt = r.read().decode("utf-8", "replace")
                return r.status, json.loads(txt) if txt else None
        except urllib.error.HTTPError as e:
            txt = e.read().decode("utf-8", "replace")
            try:
                return e.code, json.loads(txt)
            except Exception:
                return e.code, None


class Mysql:
    def __init__(self, exe, host, port, user, password, database):
        self.exe = str(exe)
        self.host = str(host)
        self.port = str(port)
        self.user = user
        self.password = password
        self.database = database

    def run(self, sql, root=False, check_rc=False):
        env = os.environ.copy()
        user = "root" if root else self.user
        pwd = os.environ.get("CITYWIRE_TEST_ROOT_PASSWORD", "") if root else self.password
        env["MYSQL_PWD"] = pwd
        args = [self.exe, "--host=" + self.host, "--port=" + self.port, "--user=" + user,
                "--database=" + self.database, "--default-character-set=utf8mb4",
                "--batch", "--raw", "--skip-column-names", "-e", sql]
        p = subprocess.run(args, capture_output=True, env=env)
        out = p.stdout.decode("utf-8", "replace").strip()
        err = p.stderr.decode("utf-8", "replace").strip()
        if check_rc and p.returncode != 0:
            raise RuntimeError("mysql failed: %s\nSQL: %s" % (err, sql))
        return p.returncode, out, err

    def one(self, sql, root=False):
        rc, out, err = self.run(sql, root=root, check_rc=True)
        rows = out.splitlines() if out else []
        return rows[0] if rows else ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--base-url", default="http://127.0.0.1:8090")
    ap.add_argument("--config", default=str(ROOT / "config.ini"))
    ap.add_argument("--mysql", default=str(Path(os.environ.get("MYSQL_HOME", "C:/Program Files/MySQL/MySQL Server 8.0")) / "bin" / "mysql.exe"))
    args = ap.parse_args()
    cp = configparser.ConfigParser()
    cp.read(args.config, encoding="utf-8")
    dbc = cp["database"]
    api = Api(args.base_url)
    my = Mysql(args.mysql, dbc["host"], dbc["port"], dbc["user"], dbc["password"], dbc["name"])

    print("MySQL audit using config: %s @ %s:%s/%s" % (dbc["user"], dbc["host"], dbc["port"], dbc["name"]))

    # 0. sanity / reset
    code, h = api.req("GET", "/api/health")
    check(code == 200 and h and h["ok"], "API health is OK before DB audit")
    code, j = api.req("POST", "/api/admin/reset", {"confirm": "RESET"})
    check(code == 200 and j["counts"] == {"cities": 12, "roads": 25, "runs": 0}, "database reset to clean sample")
    code, g0 = api.req("GET", "/api/graph")
    c0 = {c["code"]: c for c in g0["cities"]}
    jni_id, zbo_id, wfa_id, yta_id = c0["JNI"]["id"], c0["ZBO"]["id"], c0["WFA"]["id"], c0["YTA"]["id"]

    # 1. engine / collation / constraint metadata
    rc, out, err = my.run("SELECT table_name, engine, table_collation FROM information_schema.tables WHERE table_schema='citywire' AND table_name IN ('cities','roads','optimization_runs','run_components','run_edges') ORDER BY table_name")
    rows = [r.split("\t") for r in out.splitlines() if r]
    check(len(rows) == 5, "all five business tables exist")
    check(all(r[1] == "InnoDB" for r in rows), "all five tables use InnoDB")
    check(all("utf8mb4" in r[2] for r in rows), "all five tables use utf8mb4 collation")
    rc, out, err = my.run("SELECT constraint_type, COUNT(*) FROM information_schema.table_constraints WHERE table_schema='citywire' GROUP BY constraint_type")
    counts = dict((parts[0], parts[1]) for parts in (line.split("\t") for line in out.splitlines() if line))
    check(int(counts.get("FOREIGN KEY", "0")) >= 5, "foreign keys exist (>=5): %s" % counts.get("FOREIGN KEY"))
    check(int(counts.get("CHECK", "0")) >= 7, "CHECK constraints exist (>=7): %s" % counts.get("CHECK"))
    check(int(counts.get("UNIQUE", "0")) >= 4, "unique constraints exist (>=4): %s" % counts.get("UNIQUE"))
    rc, out, err = my.run("SELECT constraint_name, delete_rule FROM information_schema.referential_constraints WHERE constraint_schema='citywire' AND table_name IN ('roads','optimization_runs','run_edges','run_components') ORDER BY constraint_name")
    rules = dict(tuple(line.split("\t")[:2]) for line in out.splitlines() if line)
    check(rules.get("fk_roads_city_a") == "CASCADE" and rules.get("fk_roads_city_b") == "CASCADE", "roads FKs cascade on city deletion")
    check(rules.get("fk_runs_start_city") == "SET NULL", "optimization_runs.start_city_id becomes NULL on city deletion")
    check(rules.get("fk_run_edges_run") == "CASCADE" and rules.get("fk_run_components_run") == "CASCADE", "run child rows cascade on run deletion")
    rc, out, err = my.run("SELECT COUNT(*) FROM information_schema.key_column_usage WHERE table_schema='citywire' AND table_name='run_edges' AND referenced_table_name IS NOT NULL")
    check(out.strip() == "1", "run_edges has only run_id FK (endpoint/cost columns are snapshots, not FKs): %s" % out.strip())

    # 2. database-level rejection of invalid data
    bad_cases = [
        ("roads self loop", "INSERT INTO roads(city_a_id,city_b_id,cost,note) VALUES (%d,%d,9,'bad')" % (jni_id, jni_id)),
        ("roads reversed/unordered pair", "INSERT INTO roads(city_a_id,city_b_id,cost,note) VALUES (%d,%d,9,'bad')" % (zbo_id, jni_id)),
        ("roads duplicate unordered pair", "INSERT INTO roads(city_a_id,city_b_id,cost,note) VALUES (%d,%d,99,'dup')" % (jni_id, zbo_id)),
        ("roads zero cost", "INSERT INTO roads(city_a_id,city_b_id,cost,note) VALUES (%d,%d,0,'bad')" % (jni_id, yta_id)),
        ("roads negative cost", "INSERT INTO roads(city_a_id,city_b_id,cost,note) VALUES (%d,%d,-2,'bad')" % (jni_id, yta_id)),
        ("roads missing city FK", "INSERT INTO roads(city_a_id,city_b_id,cost,note) VALUES (%d,999999,3,'bad')" % jni_id),
        ("cities duplicate code", "INSERT INTO cities(code,name,x_coord,y_coord) VALUES ('JNI','别城',1,1)"),
        ("cities duplicate name", "INSERT INTO cities(code,name,x_coord,y_coord) VALUES ('OTHER','济南',1,1)"),
        ("cities invalid x coordinate", "INSERT INTO cities(code,name,x_coord,y_coord) VALUES ('BADX','坏城',-1,1)"),
        ("cities invalid y coordinate", "INSERT INTO cities(code,name,x_coord,y_coord) VALUES ('BADY','坏城',1,641)"),
    ]
    for name, sql in bad_cases:
        rc, out, err = my.run(sql)
        check(rc != 0, "DB constraint rejects " + name, err[:160])
    rc, out, err = my.run("SELECT COUNT(*) FROM roads")
    check(out.strip() == "25", "rejected inserts did not change road count (still 25)")

    # 3. API CRUD + run_edges/JSON snapshot audit
    code, j = api.req("POST", "/api/cities", {"code": "AUD", "name": "审计城", "x": 700, "y": 520, "description": "DB audit"})
    check(code == 201, "audit city created through API")
    audit_city = j.get("id") if j else None
    code, j = api.req("POST", "/api/roads", {"city_a_id": audit_city, "city_b_id": jni_id, "cost": 17.5, "note": "审计接线"})
    check(code == 201, "audit road created through API")
    audit_road = j.get("id") if j else None
    code, opt = api.req("POST", "/api/optimize", {"algorithm": "both", "start_city_id": jni_id})
    check(code == 200 and len(opt["runs"]) == 2, "two optimized runs created through API")
    for entry in opt["runs"]:
        run_id = entry["run_id"]; r = entry["result"]
        rc, out, err = my.run("SELECT COUNT(*) FROM run_edges WHERE run_id=%d" % run_id)
        check(out.strip() == str(r["selected_count"]), "run_edges row count matches selected_count for run #%d" % run_id)
        rc, out, err = my.run("SELECT COUNT(*) FROM run_components WHERE run_id=%d" % run_id)
        check(out.strip() == str(r["component_count"]), "run_components row count matches component_count for run #%d" % run_id)
        rc, out, err = my.run("SELECT JSON_VALID(result_json), JSON_LENGTH(JSON_EXTRACT(result_json,'$.steps')) FROM optimization_runs WHERE id=%d" % run_id)
        parts = out.split("\t") if out else ["0", "0"]
        check(len(parts) >= 2 and parts[0] == "1" and parts[1] == str(len(r["steps"])), "result_json is valid JSON with all backend steps for run #%d" % run_id)
        if r["algorithm"] == "kruskal":
            rc, out, err = my.run("SELECT CONCAT(u_name,'|',v_name,'|',cost) FROM run_edges WHERE run_id=%d ORDER BY selection_order LIMIT 1" % run_id)
            first = r["selected_edges"][0]
            expect = "%s|%s|%s" % (first["u_name"], first["v_name"], ("%.2f" % first["cost"]))
            check(out.strip() == expect, "run_edges snapshot endpoint/cost match result JSON for Kruskal run")
            rc, out, err = my.run("SELECT start_city_id IS NULL, start_city_name IS NULL FROM optimization_runs WHERE id=%d" % run_id)
            check(out.strip() == "1\t1", "Kruskal run start city is NULL in database")
        if r["algorithm"] == "prim":
            rc, out, err = my.run("SELECT start_city_name FROM optimization_runs WHERE id=%d" % run_id)
            check(out.strip() == "济南", "Prim run stores start city snapshot name")

    # 4. real transaction rollback using a temporary trigger (needs a privileged account)
    root_pwd = os.environ.get("CITYWIRE_TEST_ROOT_PASSWORD")
    if root_pwd:
        # make a second audit city+road so we can attempt cascade delete
        code, j = api.req("POST", "/api/cities", {"code": "RBK", "name": "回滚测试城", "x": 720, "y": 540, "description": "rollback test"})
        rbk_city = j.get("id") if j else None
        check(code == 201, "rollback city created")
        code, j = api.req("POST", "/api/roads", {"city_a_id": rbk_city, "city_b_id": zbo_id, "cost": 9.9, "note": "rollback road"})
        rbk_road = j.get("id") if j else None
        check(code == 201, "rollback road created")
        my.run("DROP TRIGGER IF EXISTS cw_test_block_road_delete", root=True)
        rc, out, err = my.run("CREATE TRIGGER cw_test_block_road_delete BEFORE DELETE ON roads FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='simulated road delete failure'", root=True)
        check(rc == 0, "temporary failure-injection trigger created", err[:200])
        try:
            code, j = api.req("DELETE", "/api/cities/%d" % rbk_city)
            check(code == 500 and j and j["error"]["code"] == "DATABASE_ERROR", "delete city reports controlled 500 when road deletion fails")
            code, c = api.req("GET", "/api/cities/%d" % rbk_city)
            check(code == 200 and c and c["city"]["code"] == "RBK", "city remains after failed delete (transaction rolled back)")
            code, r = api.req("GET", "/api/roads/%d" % rbk_road)
            check(code == 200 and r and r["road"]["id"] == rbk_road, "associated road remains after failed delete (transaction rolled back)")
            rc, out, err = my.run("SELECT (SELECT COUNT(*) FROM cities WHERE id=%d), (SELECT COUNT(*) FROM roads WHERE id=%d)" % (rbk_city, rbk_road))
            check(out.strip() == "1\t1", "database direct check confirms both rows survived rollback")
        finally:
            my.run("DROP TRIGGER IF EXISTS cw_test_block_road_delete", root=True)
        code, j = api.req("DELETE", "/api/cities/%d" % rbk_city)
        check(code == 200 and j.get("removed_roads") == 1, "after trigger is removed, city+road delete succeeds atomically")
        rc, out, err = my.run("SELECT (SELECT COUNT(*) FROM cities WHERE id=%d), (SELECT COUNT(*) FROM roads WHERE id=%d)" % (rbk_city, rbk_road))
        check(out.strip() == "0\t0", "both city and associated road absent after successful transaction")
    else:
        skip("real application transaction rollback via failure-injection trigger", "CITYWIRE_TEST_ROOT_PASSWORD not set")

    # 5. snapshot after road edit/delete: normalized snapshot is independent
    # choose the road used as first Kruskal edge in both-run result
    krun = next(e for e in opt["runs"] if e["result"]["algorithm"] == "kruskal")
    krun_id = krun["run_id"]; first = krun["result"]["selected_edges"][0]
    road_idx = first["edge_index"]
    code, rg = api.req("GET", "/api/graph")
    the_road = rg["roads"][road_idx]
    original_cost = the_road["cost"]
    code, j = api.req("PUT", "/api/roads/%d" % the_road["id"], {"city_a_id": the_road["city_a_id"], "city_b_id": the_road["city_b_id"], "cost": original_cost + 100, "note": the_road["note"] + "（审计修改）"})
    check(code == 200, "selected road modified after run")
    code, det = api.req("GET", "/api/runs/%d" % krun_id)
    check(code == 200 and det["result"]["selected_edges"][0]["cost"] == first["cost"], "old result JSON still has original selected-edge snapshot cost after road edit")
    rc, out, err = my.run("SELECT cost FROM run_edges WHERE run_id=%d AND selection_order=1" % krun_id)
    check(out.strip() == ("%.2f" % first["cost"]), "run_edges snapshot cost unchanged after road edit")
    code, j = api.req("DELETE", "/api/roads/%d" % the_road["id"])
    check(code == 200, "selected road deleted after run")
    code, det = api.req("GET", "/api/runs/%d" % krun_id)
    check(code == 200 and len(det["result"]["selected_edges"]) == krun["result"]["selected_count"], "old run snapshot still complete after selected road deletion")
    rc, out, err = my.run("SELECT COUNT(*) FROM run_edges WHERE run_id=%d" % krun_id)
    check(out.strip() == str(krun["result"]["selected_count"]), "run_edges snapshot rows survive road deletion")

    # 6. cleanup
    code, j = api.req("POST", "/api/admin/reset", {"confirm": "RESET"})
    check(code == 200 and j["counts"] == {"cities": 12, "roads": 25, "runs": 0}, "audit cleanup/reset restores clean sample")

    print("\n==================================================")
    print("DATABASE AUDIT: %s (%d checks, %d failures, %d skipped)" % ("PASS" if not FAILURES else "FAIL", len(RESULTS), len(FAILURES), len(SKIPS)))
    for f in FAILURES:
        print(" - " + f)
    if SKIPS:
        print("SKIPPED:", "; ".join(SKIPS))
    print("==================================================")
    return 0 if not FAILURES else 1


if __name__ == "__main__":
    sys.exit(main())