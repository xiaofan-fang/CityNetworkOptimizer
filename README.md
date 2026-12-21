# 城市通信网络布线优化系统（CLion / CMake 工程）

> 青岛理工大学 · 网络空间安全 · 《数据结构与算法分析课程设计》  
> 小组成员：房长坤、邱昊

基于最小生成树的城市通信网络布线优化系统。C17 后端实现 Kruskal、Prim、连通分量与最小生成森林，并通过 MySQL Connector/C 持久化；前端为原生 HTML / CSS / JavaScript / SVG，算法可视化右栏同步展示带语法高亮的核心代码并对当前执行行做单步高亮。项目通过 CMake 配置，可直接用 CLion 打开本目录运行。

> GitHub 仓库：https://github.com/xiaofan-fang/CityNetworkOptimizer  
> main 分支仅保留 CLion 工程本体；课程设计报告、截图、测试资料在 report 分支的 docs/ 目录。

## 一、用 CLion 打开并运行（答辩推荐）

1. 启动 CLion 2026.2。
2. 选择 **File → Open**，选中本项目的 **CityNetworkOptimizer** 文件夹（本 README 所在目录），以 CMake 项目打开。
3. 等待 CLion 完成 CMake 同步（Project 树出现 `citywire_server`、`citywire_tests`、`citywire_bench` 等目标）。
   - 工具链：CLion 2026.2 自带的 **MinGW GCC 15.2（x64）+ Ninja**，或 Visual Studio 的 MSVC（x64）+ Ninja，均可。
   - CMakeLists.txt 通过系统环境变量 **MYSQL_HOME**（本机为 `D:\MYSOL program`）找到 MySQL Connector/C。
   - 如果 CMake 提示找不到 MySQL：Settings → Build, Execution, Deployment → CMake 的 CMake options 加入 `-DMYSQL_ROOT="D:/MYSOL program"`，点 Reload CMake Project。
4. 右上角运行配置选择 **citywire_server**，点绿色三角 Run（或 Shift+F10）。
   - 程序在 127.0.0.1:8080 启动，并自动打开默认浏览器；
   - 如未自动打开，在浏览器手动访问 http://127.0.0.1:8080/ ；
   - 点红色方块 Stop 结束，或在 Run 工具窗口停止。
5. 如果 8080 已被占用，程序会自动尝试 8081、8082……，以控制台中的 `[服务] 已监听：…` 为准。

**前提**：MySQL 服务 **MySQL96** 必须正在运行。数据库连接按以下优先级读取：

1. 系统环境变量 **CITYWIRE_DB_HOST / CITYWIRE_DB_PORT / CITYWIRE_DB_NAME / CITYWIRE_DB_USER / CITYWIRE_DB_PASSWORD**（任意已设置项优先于文件）；
2. 根目录 **config.ini** 的 [database] 段（本机当前使用 MySQL 的 root 账号，密码仅在本机该被忽略的文件中；请不要提交/外发 config.ini）。

如需重建数据库，管理员执行 database/schema.sql 与 database/seed.sql，并把账号密码写入 config.ini（格式见 config.example.ini）。

## 二、目录说明（CLion 里只保留工程内容）

~~~text
CityNetworkOptimizer/
├─ CMakeLists.txt            CMake 工程（citywire_server / citywire_tests / citywire_bench / CTest）
├─ README.md
├─ config.ini                本机数据库连接配置（含密码，勿提交）
├─ config.example.ini        占位符示例
├─ LICENSE / THIRD_PARTY_NOTICES.md
├─ src/                      后端 C17 源码：graph/dsu/minheap/algorithms/db/api/main 等
├─ include/                  后端头文件
├─ web/                      前端：index.html / styles.css / app.js / favicon.svg
├─ database/                 schema.sql / seed.sql
├─ third_party/mongoose/     Mongoose 7.20 源码与许可
└─ tests/                    test_core.c、benchmark.c、api_integration.py、db_audit.py
~~~

CLion 会自行生成 `cmake-build-debug/`（构建目录，可删、无需提交）。

**报告、截图、架构图、测试日志、开发脚本已移到项目外的同级目录**，不在 CLion 工程树里（GitHub 的 report 分支也保存了一份：https://github.com/xiaofan-fang/CityNetworkOptimizer/tree/report/docs ）：

- `../CityNetworkOptimizer_报告与资料/docs/`：课程设计报告 DOCX/PDF、架构图、E-R 图、流程图、界面截图、测试日志、数据字典等。
- `../CityNetworkOptimizer_报告与资料/scripts/`：仅开发用的生成/重建脚本，平时不用。
- `../CityNetworkOptimizer_直接运行版/`：独立可执行版（城市通信网络布线优化系统.exe + DLL + web + config），可双击运行；CLion 答辩不需要它。

## 三、运行注意事项

- **不要直接双击 web/index.html**：前端必须通过后端 HTTP 服务访问。
- 不要移动根目录的 config.ini 与 web/。CLion Run 的默认工作目录是项目根目录，程序也会向上搜索 config.ini。
- citywire_server 是控制台程序，日志在 CLion 的 Run 工具窗口。
- 在 DataGrip 中看数据：@localhost 数据源刷新后可见 citywire 库（cities、roads、optimization_runs、run_components、run_edges 五张表）。本机 MySQL 为 9.6.0。
- 不用 CLion 时的等价构建命令：先在 Visual Studio 开发者环境运行  
  `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYSQL_ROOT="D:/MYSOL program"`，再运行 `cmake --build build`。

## 四、测试与报告

- CMake 目标：citywire_server（运行）、citywire_tests（C 核心）、citywire_bench（基准）；CTest 注册 citywire_core_tests 与 citywire_api_integration。
- 归档结果：C 核心 **31,097 checks**、REST API **150 checks**、数据库审计 **51 checks**、CTest **2/2 通过**、10 个规模 × 7 次性能基准。详细方法见 ../CityNetworkOptimizer_报告与资料/docs/测试方案与测试清单.md。
- 报告、截图、性能图表、数据字典、答辩稿都在 ../CityNetworkOptimizer_报告与资料/docs/；请从 `城市通信网络布线优化系统_课程设计报告.pdf` 开始看。
- 报告中有【待填写】项与待本人确认的个人心得，提交前请查看 ../CityNetworkOptimizer_报告与资料/docs/待填写与待确认信息.md。

## 五、已知限制

- 实际数据库为 MySQL 9.6.0；未在 MySQL 8.0 或 Linux 上重新测试。Windows 下已实测 MSVC 19.51 与 CLion MinGW GCC 15.2 两套工具链。服务仅本机 127.0.0.1 的 HTTP，未做并发/公网压测。
- 样例数据为课程验证用构造数据：12 城 / 25 路（连通），10 城 / 12 路（2 分量）；坐标为绘图坐标，成本单位为万元，仅示相对造价。
- 性能基准只代表本机、本实现、已测范围（最大 200 城 / 19,900 路）；不构成对任意图的性能承诺。
