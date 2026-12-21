# 测试结果归档

本目录是最终运行留下的实际日志，不是手写摘要。

| 文件 | 内容 | 关键结果 |
|---|---|---|
| core_tests.txt | build\citywire_tests.exe 的输出（2026-12-21 重跑保存） | PASS，31097 checks，0 failures，7.365 ms |
| ctest_LastTest.log | CTest 最近一次运行中两个测试的完整输出 | 从头到尾含逐条 PASS：核心 31097、API 150 checks（0 failures） |
| ctest_summary.txt | CTest 终端汇总（由 UTF-16 输出转成 UTF-8） | 2/2 passed，2.57 s；core 0.02 s、API 2.54 s（最近一次重跑；报告正文的 2.11 s 为较早一次通过运行，计数一致） |
| db_audit.txt | tests/db_audit.py 在运行中的 8080 服务上的完整输出（管理员密码通过临时环境变量传入） | PASS，51 checks，0 failures，0 skipped；含触发器强制回滚 |

复现命令和所有覆盖点见 [../测试方案与测试清单.md](../测试方案与测试清单.md)。注意：重跑 CTest 的 API 测试或 db_audit 会调用 admin reset，把历史运行清空并重设当前样例；本次归档后已重新建立 6 条演示运行（#1–#6）。
