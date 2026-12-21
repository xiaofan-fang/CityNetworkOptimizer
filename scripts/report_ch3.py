# -*- coding: utf-8 -*-
"""第 3 章 实现与测试。"""
from pathlib import Path
from report_lib import *
ROOT = Path(__file__).resolve().parents[1]
FIG = ROOT / 'docs' / 'screenshots'
PERF = ROOT / 'docs' / 'performance'


def write(doc):
    add_heading1(doc, '第3章  实现与测试', page_break=True)
    add_body(doc, '本章先说明工程构建、核心模块、数据库访问与界面的实现方式，并给出实际运行截图；再按“C 核心测试—REST API 集成测试—数据库审计—浏览器验收—真实性能基准”的顺序报告测试方法、测试用例与结果。所有截图和数据都来自本项目在本机上的实际运行，未使用伪造结果；具体日志与原始 CSV 保存在 docs/test_results/ 和 docs/performance/ 中。')

    add_heading2(doc, '3.1  功能实现')
    add_heading3(doc, '3.1.1  工程组织、构建与启动')
    add_body(doc, '工程用 CMake 管理，C 源文件按职责分成静态库和可执行文件：citywire_core（图、并查集、堆、算法、时间与通用错误）、citywire_storage（MySQL 访问、配置、样例数据）、citywire_text（动态字符串、JSON、序列化）、citywire_mongoose（Mongoose 7.20），可执行文件 citywire_server 链接它们；测试与基准分别生成 citywire_tests 和 citywire_bench。CMake 在 MSVC 下启用 C17、/utf-8、/W4，在构建完成后把 libmysql.dll、libssl-3-x64.dll、libcrypto-3-x64.dll 和 web/ 目录复制到可执行文件旁，确保复制到别处也能运行。')
    add_body(doc, '构建入口可使用仓库中的 scripts/build.ps1：脚本通过 vswhere 找到 Visual Studio 的 vcvars64.bat，自动定位 CMake/Ninja，读取或提示 MYSQL_ROOT 作为 MySQL 安装目录，执行配置与编译；也可以手动执行等价的 CMake 命令。启动用 scripts/run.ps1 或直接运行 build/citywire_server.exe；程序支持 --config、--web-root、--port、--no-browser 和 --help。没有 --port 时优先使用配置中的端口，被占用时顺序尝试后续端口，最多尝试 30 个；默认监听 127.0.0.1，不暴露到公网。若数据库连接失败，程序仍会启动 HTTP 服务并让浏览器显示明确的故障页面，便于用户看到真正原因。')
    add_code(doc, r'''# PowerShell（在项目根目录；<MySQLInstallRoot> 替换为本机 MySQL 安装目录）
.\scripts\build.ps1 -MysqlRoot "<MySQLInstallRoot>"
.\scripts\setup_db.ps1 -MysqlRoot "<MySQLInstallRoot>"    # 建库、建应用账号并写入 config.ini
.\scripts\run.ps1 -Port 8080
# 或手动：cmake -S . -B build -G Ninja -DMYSQL_ROOT=... -DCMAKE_BUILD_TYPE=Release
#         cmake --build build；ctest --test-dir build --output-on-failure''', caption='代码 3-1  典型构建、初始化数据库与启动方式')
    add_body(doc, '配置读取的优先级为环境变量覆盖 config.ini：CITYWIRE_DB_HOST、CITYWIRE_DB_PORT、CITYWIRE_DB_USER、CITYWIRE_DB_PASSWORD、CITYWIRE_DB_NAME、CITYWIRE_WEB_ROOT、CITYWIRE_HTTP_PORT。仓库只提交 config.example.ini（占位符），实际的 config.ini 在 .gitignore 中；setup_db.ps1 为本机创建只授予 citywire 库 SELECT/INSERT/UPDATE/DELETE 的应用账号，并把随机生成的应用密码写入被忽略的 config.ini，不在源码或文档中记录密码。本次实际使用的账号为 citywire_app@127.0.0.1 / localhost；测试需要注入触发器时另用环境变量提供管理员连接，脚本本身不保存该密码。')

    add_heading3(doc, '3.1.2  核心算法的实现要点')
    add_body(doc, '第 2 章已经给出了图、并查集、小顶堆和两个算法主循环的核心代码。实现上还有几个与正确性、可复现性相关的要点：第一，所有排序与比较都使用明确的全序决胜键。Kruskal 的边排序键是 (cost,u,v,id)，Prim 的堆比较器是 (cost,vertex,edge_index,parent)，因此即使边权相同，同一张图、同一输入顺序也得到确定的选中边顺序和步骤序列。第二，步骤记录由 capture_steps 开关控制，API 请求固定传 1，性能基准传 0；所以界面上的累计成本和操作数是真实执行值，而性能测试测的是纯核心算法。第三，comparison_count 和 operation_count 按各自算法的明确定义计算：Kruskal 的关键操作数=排序比较+Find 调用+边考察，比较次数=排序比较；Prim 的关键操作数=邻接扫描+Push+Pop+成功松弛，比较次数=堆比较+key 比较。界面和报告都不把这两个不同口径的“关键操作数”直接等同比较。')
    add_body(doc, '在连通样例 12 城市 / 25 道路上的界面运行（带步骤记录）中，Kruskal 共 27 步，关键操作数 167，比较次数 92，界面显示的 elapsed_ns 约 0.030 ms；Prim 从济南出发共 56 步，关键操作数 131，比较次数 119，约 0.064 ms。两者都选出 11 条边、1 个连通分量、总成本 336.00 万元，且本次选中边集合一致。这里的毫秒数包含步骤采集、格式化与 API 开销，只用于回放界面的参考，不能与 3.2.4 节关闭步骤采集的基准时间混淆；同一算法重复运行的时间会有波动，报告用 7 次的中位数进行比较。')
    add_body(doc, '边界实现方面，algorithm_run 先调用 graph_validate，再判断 n=0（结果 empty，选边 0）和 n=1（结果 trivial，选边 0）；对于非连通图，Kruskal 在并查集合并结束后用 BFS 的 C 设置 result_kind=msf，message 明确写“网络不连通：不存在覆盖全部城市的单棵最小生成树”；Prim 则在外层按照 BFS 给出的分量次序，对每个分量选择其最小下标顶点作为起点，逐分量重置 key、堆和 visited 状态，每个分量完成后发 STEP_COMPONENT_DONE。selected_count 必须等于 n−C（n>0 时），API 集成测试对此逐例断言。对于等权边，两种算法可能得到不同的具体边集，但总成本必须相同；对比页面分别显示“选中边集合一致”与“总成本一致、边集不同”两种结论。')

    add_heading3(doc, '3.1.3  数据库访问、安全与异常处理')
    add_body(doc, '数据库访问由 db.c 封装：每次数据库操作先 mysql_stmt_init、mysql_stmt_prepare，再用 MYSQL_BIND 数组绑定整数、双精度、字符串、NULL 等参数，执行后再取结果或 LAST_INSERT_ID()。db.c 中最常见的模式是“准备语句—绑定—执行—检查错误—取结果—关闭语句”；任何 SQL 文本都是固定的，用户输入只出现在绑定参数中，不拼接到 SQL 字符串。数据库连接失败时，health 接口返回 503 和可读错误，前端进入数据库故障覆盖层；若连接中途断开，访问层可重连后重新执行当前读操作。所有表使用 InnoDB 事务；db_delete_city 在同一事务中删除关联道路和城市，db_insert_run 在同一事务中插入运行、分量与选中边，失败时调用回滚并释放绑定缓冲区。')
    add_body(doc, 'Web 接口采用统一的 JSON 格式：成功为 {ok:true,...}，失败为 {ok:false,error:{code,message,field?}}，与 200/201 或 4xx/5xx 状态码一致。输入校验覆盖 JSON 严格解析（拒绝 NaN、Infinity、尾逗号和重复键）、类型、范围、唯一性、端点存在性、重复无序对和禁用字段等；例如坐标越界会返回字段名 x、重复无向边返回 409 ROAD_EXISTS、自环或零成本返回 400 字段级错误、错误 Content-Type 返回 415、超大请求体返回 413、未知方法返回 405。所有 API 和静态响应都带安全响应头，包括 Content-Security-Policy、X-Content-Type-Options: nosniff、Referrer-Policy、X-Frame-Options 和 Cache-Control: no-store（API）；API 的 CSP 为 default-src “none”，页面静态 CSP 只允许 “self” 及内联样式，不加载外部脚本。')
    add_body(doc, '请求来源还有本机边界：服务只绑定 127.0.0.1；API 写操作检查 Host 和 Origin，只接受本机来源，非本机 Host 或 Origin 返回 403。静态路由不使用用户路径直接拼文件，而只匹配 /、/index.html、/styles.css、/app.js、/favicon.svg 五个白名单；对 /../、编码穿越、绝对路径、未知静态文件都返回 404。前端渲染用户提供的名称、编码、备注等一律用 textContent 或 setAttribute 设置受控属性，不把拼接的 HTML 写入 innerHTML；JSON 转义函数还转义了 <、>、&，形成后端输出和前端 DOM 两端的 XSS 防护。')
    add_table(doc, '表 3-1  主要 REST API 与关键约定', ['方法与路径', '作用', '关键约定 / 说明'], [
        ['GET /api/health', '健康检查', '校验连接和 5 张表；数据库异常返回 503 DB_UNAVAILABLE，不泄漏密码。'],
        ['GET /api/dashboard\n/api/graph', '总览数据与当前图', '返回 12/25 等计数、C 端连通分量、图指纹、最近方案摘要；图接口含城市、道路、坐标。'],
        ['GET/POST /api/cities\nGET/PUT/DELETE /api/cities/:id\nPATCH /api/cities/:id/position', '城市 CRUD 与坐标保存', '名称/编码唯一；坐标范围 CHECK；删除前二次确认，事务级联道路；快照不受影响。'],
        ['GET/POST /api/roads\nGET/PUT/DELETE /api/roads/:id', '道路 CRUD', '端点规范化为 a<b；拒绝自环、负/零成本、重复无序对；错误带字段名。'],
        ['POST /api/optimize', '运行 Kruskal / Prim / both', 'body {algorithm:"kruskal"|"prim"|"both", start_city_id?}；返回 run_id、summary 和完整 result（含 steps）；同时保存运行。'],
        ['GET /api/runs?limit=\nGET/DELETE /api/runs/:id', '历史列表、快照、删除', '详情从 result_json、run_components、run_edges 恢复；删除只影响该运行；不存在返回 404。'],
        ['POST /api/samples/load', '导入连通 / 非连通样例', '确认 LOAD；保留已有运行；样例是课程用构造数据。'],
        ['POST /api/admin/clear\n/api/admin/reset', '清空 / 恢复初始演示数据', '必须提交 confirm 字段（CLEAR / RESET）；reset 会清空运行历史并恢复 12/25。'],
    ], [4.4, 2.5, 7.6], aligns=['left', 'left', 'left'], font_size=8.8)

    add_heading3(doc, '3.1.4  界面实现与运行截图')
    add_body(doc, '前端为单页应用，index.html 中只有页面骨架与各页容器，app.js 用 hash 路由在 #/overview、#/editor、#/algorithm、#/comparison、#/history、#/data 六个页面间切换：路由变化时加载当前图、当前方案或对应历史；所有状态由 fetch 的 JSON 驱动。SVG 画布用 viewBox、节点组和边组重绘，节点按后端分量标签着色，已接纳实线、拒绝虚线、候选点线、当前边琥珀色高亮；拖拽时用 pointer 事件，松开后用 PATCH 保存坐标并刷新。表单校验出错时在字段下或 Toast 中显示后端返回的具体错误，危险操作使用对话框二次确认。下面按功能顺序给出实际界面截图（截图分辨率 2549×1242/2392×1752 等，报告为适配页面按比例缩小）。')
    add_body(doc, '（1）系统总览。导入连通样例并运行“重新优化网络”后，总览显示 12 城市 / 25 道路、全网连通、最近方案总成本 336.00 万元，最近方案列表有 Kruskal 运行 #1 和 Prim 运行 #2；拓扑快照以较深颜色高亮最近一次选中边，侧边栏显示数据库连接状态。首次打开若没有运行记录，则显示空状态和“立即优化网络”按钮。', first_indent=True)
    add_portrait_figure(doc, FIG / '01_overview.png', '图 3-1  连通样例优化后的系统总览（12 城市 / 25 道路，总成本 336.00 万元）', 14.2)
    add_body(doc, '（2）网络图编辑。图 3-2 显示选中济南节点后的界面：画布有 12 个城市和 25 条带成本标签的道路，检查器显示编码 JNI、数据库 ID #1、坐标 (265.00,270.00)、所属连通分量 C1 和关联道路 5 条；右侧有编辑信息与删除城市按钮，顶部有添加城市和添加道路。画笔下方提示“拖动节点自动保存坐标”。我们在浏览器中实际完成过添加城市、拖拽节点后 PATCH 保存、二次确认删除城市等操作，删除时后端在同一事务中移除关联道路。')
    add_portrait_figure(doc, FIG / '02_editor.png', '图 3-2  网络图编辑页面：选中济南节点，右侧显示节点检查器', 14.2)
    add_body(doc, '（3）Kruskal 算法可视化。图 3-3 是运行 #1 的第 15/27 步：此时已接纳 11 条边、拒绝 3 条边、连通分量 1、累计成本 336.00 万元，当前考察的边（琥珀色）连接济宁—枣庄，成本 41.00 万元并被接纳；右侧执行座舱显示本次接纳理由“两端属于不同的连通分量，不会成环”。图中绿色实线为已接纳边，红色虚线为已拒绝边；选中节点的光环表示当前边端点。')
    add_portrait_figure(doc, FIG / '03_kruskal.png', '图 3-3  Kruskal 回放第 15 步：已接纳 11 条边，当前接纳济宁—枣庄 41.00 万元', 14.2)
    add_body(doc, '（4）Prim 算法可视化与时间线。图 3-4 是运行 #2 的第 28/56 步：Prim 从济南出发，当前扫描城市为青岛，累计 135.00 万元、已接纳 5 条边、已拒绝 7 条边；蓝色点线是堆中的 8 条候选边，当前边青岛—烟台 38.00 万元，正把烟台的 key 从 44.00 更新为 38.00 并压入小顶堆。图 3-5 是同一状态向下滚动后的执行步骤时间线与已接纳线路表，可以点击任一步跳到该状态；卡片上的关键操作数 131、比较次数 119、耗时 0.064 ms 均来自该次 C 后端实际运行。')
    add_portrait_figure(doc, FIG / '04_prim.png', '图 3-4  Prim 回放第 28 步：从济南出发，松弛青岛—烟台 38.00 万元候选', 14.2)
    add_portrait_figure(doc, FIG / '04b_prim_timeline.png', '图 3-5  Prim 的执行步骤时间线与已接纳线路列表（局部）', 14.2)
    add_body(doc, '（5）结果与对比。图 3-6 为同一张连通图上的同期对比：Kruskal（运行 #1）与 Prim（运行 #2）均为 336.00 万元、11 条选中边、1 个连通分量，选中边集合一致；Kruskal 的关键操作数 167、比较 92、实测 0.030 ms，Prim 为 131、119、0.064 ms。页面对“成本一致”“选中边数一致”“边集一致”分别给出验证结果，并公开了两种操作数口径；下方的两张选中线路表和图可在 Kruskal 与 Prim 的选中拓扑之间切换。')
    add_portrait_figure(doc, FIG / '05_comparison.png', '图 3-6  连通样例的 Kruskal / Prim 结果对比：总成本 336.00 万元', 14.2)
    add_body(doc, '（6）非连通图与最小生成森林。导入 10 城市 / 12 道路的非连通样例后，Prim 回放（图 3-7）在完成第一个分量后选择济宁作为第二个连通分量的起点，节点以两种颜色区分分量；页面顶部提示“网络不连通：不存在覆盖全部城市的单棵最小生成树。后端已按 2 个连通分量生成最小生成森林，各分量成本合计 244.00 万元”。对比页面（图 3-8）给出 Kruskal 与 Prim 均为 244.00 万元、8 条边、2 个连通分量的结果，并列出 C1（5 城、5 条边、140.00 万元）与 C2（4 城、3 条边、104.00 万元）的分量成本；它明确不使用“单棵最小生成树”这一称呼。')
    add_portrait_figure(doc, FIG / '07_disconnected_algorithm.png', '图 3-7  非连通样例的 Prim 回放：进入第 2 个连通分量，累计成本 140.00 万元', 14.2)
    add_portrait_figure(doc, FIG / '08_disconnected_comparison.png', '图 3-8  非连通样例的结果对比：最小生成森林 244.00 万元、2 个分量', 14.2)
    add_body(doc, '（7）历史方案与不可变快照。图 3-9 是六个运行记录的历史列表：运行 #1 / #2（连通，336.00）、#3 / #4（非连通，244.00，结果列显示“最小生成森林·2 个分量”）、#5 / #6（重新导入连通样例后的 336.00）。表中有算法、图规模、结果类型、成本、耗时、操作数以及查看快照和删除按钮，可按算法筛选。图 3-10 打开了运行 #4 的只读快照：地图、244.00 万元、2 个分量、8 条选中边和两行分量汇总都从数据库快照还原；图上文字说明“后来修改或删除城市、道路不会改变这里”。在 API 测试中删除临时城市后，旧运行仍保留 13 城市 / 26 道路和原选中边；界面截图也取自实际保存的运行记录。')
    add_portrait_figure(doc, FIG / '09_history.png', '图 3-9  历史方案列表：六条运行记录与算法/结果筛选', 14.2)
    add_portrait_figure(doc, FIG / '10_run_snapshot.png', '图 3-10  运行 #4 的不可变结果快照（非连通 MSF：244.00 万元、2 个分量）', 14.2)
    add_body(doc, '（8）数据管理与持久化状态。图 3-11 显示数据管理页面：MySQL 9.6.0 已连接、utf8mb4、当前 12 条城市、25 条道路、2 条运行记录；页面提供连通样例与非连通样例的导入按钮（保留历史）、恢复初始演示数据与清空全部数据的危险操作区，以及 cities 和 roads 的数据库表。这里的城市数据与种子数据一致，ID 连续为 1..12，说明建库脚本和种子脚本已真实执行。')
    add_portrait_figure(doc, FIG / '06_data_management.png', '图 3-11  数据管理页面：MySQL 已连接，数据库城市 / 道路与运行记录', 14.2)
    add_body(doc, '（9）数据库异常的显式提示。为了验证故障界面，在不影响正式服务的前提下，用一份密码错误的临时配置启动第二个服务并访问首页。健康检查返回 503，页面被全屏遮罩接管，显示“数据库尚未就绪”，给出 MySQL 服务、config.ini、建库脚本和账号授权等排查顺序，但没有显示实际密码；修改配置后可点“重新检查连接”。图 3-12 为当时的真实截图。')
    add_portrait_figure(doc, FIG / '11_db_error_overlay.png', '图 3-12  数据库连接失败时的全屏提示与修复指引', 14.2)
    add_body(doc, '界面还处理了空状态、加载与错误反馈：空图时画布显示没有城市的空状态，图无运行记录时总览给出优化入口；当网格内容过长时只滚动列表；刷新过程有禁用按钮和进度提示；后端错误会以 Toast 或字段错误显示，不会无声失败。界面在 1699×828 的浏览器视口与 1.5 设备像素比下验收，在上述截图过程中通过程序驱动的 DOM 点击/输入与真实鼠标操作结合完成。')

    add_heading2(doc, '3.2  测试用例')
    add_heading3(doc, '3.2.1  测试层次、环境与执行方式')
    add_body(doc, '测试按由内到外的顺序分为五层：① C 核心单元测试，不依赖数据库和网络，直接验证并查集、堆、图校验、算法正确性与随机图暴力对照；② REST API 集成测试，用 Python 标准库启动一个独立的城市布线服务实例，在临时空闲端口上对真实 HTTP、真实 MySQL 进行 CRUD、优化、错误和安全测试，并检查重启后的持久化；③ 数据库约束与回滚审计，使用 mysql 命令行客户端直连数据库，检查表结构/字符集/约束，并用临时触发器注入删除失败以验证事务回滚；④ 浏览器端到端验收，在真实浏览器中对六个页面、表单、拖拽保存、动画回放、确认对话框和数据库故障状态进行操作；⑤ 真实性能基准，不经过 HTTP，只测 C 核心。前 3 层是自动化的，后两层为界面验收和实测数据采集。')
    add_body(doc, '执行方式：在项目根目录执行 ctest --test-dir build --output-on-failure 会运行 citywire_core_tests 与 citywire_api_integration 两个测试；数据库审计另需已启动的服务和 mysql 客户端，可执行 python tests/db_audit.py --base-url http://127.0.0.1:8080；性能测试执行 build/citywire_bench.exe --out docs/performance/benchmark_raw.csv --repeats 7。API 测试会多次执行 admin reset 恢复到 12 城市 / 25 道路 / 0 运行，结束时也清理测试数据，因此测试可重复运行。数据库审计的故障注入需要设置一个仅用于本地测试的管理员环境变量（不写入源码或报告）；若不设置则跳过该条真实回滚用例，其余约束检查照常执行。')
    add_table(doc, '表 3-2  测试层次与最终执行结果', ['层次', '入口 / 工具', '覆盖重点', '结果'], [
        ['C 核心单元测试', 'ctest → citywire_tests；tests/test_core.c', 'DSU 路径压缩/按秩；小顶堆；图校验；经典 MST；空图/单城市/非连通/等权；90 个随机图与暴力结果对照；结果快照独立。', '31,097 checks\n0 failures'],
        ['REST API 集成测试', 'ctest → citywire_api_integration；tests/api_integration.py', '健康/图/城市/道路 CRUD；字段校验与统一错误；Host/Origin；路径穿越；安全头；优化与步骤 schema；快照不变；重启持久化；MSF；空图；清空与恢复；密码泄漏检查。', '150 checks\n0 failures'],
        ['数据库审计', 'tests/db_audit.py + mysql CLI', '5 表 InnoDB/utf8mb4、键/CHECK；数据库层非法值；JSON 步数/成本一致性；触发器注入失败验证 DELETE 城市事务回滚；改价/删道路后旧快照不变。', '51 checks\n0 failures'],
        ['浏览器验收', '真实浏览器 + 截图', '六个页面、删除确认、拖拽保存、算法播放/单步/重置、对比切换、历史快照、非连通、错误遮罩等。', '通过；关键截图见图 3-1 至 3-12'],
        ['性能基准', 'citywire_bench；tests/benchmark.c', '10 个图规模/密度 × 7 次重复；关闭步骤采集；两算法成本与选边数一致；记录真实耗时、操作数与比较数。', '70 行原始数据；成本全部一致'],
    ], [1.8, 3.1, 7.7, 1.9], aligns=['left', 'left', 'left', 'center'], font_size=8.4)
    add_body(doc, '本轮最终运行于 2026-12-21：ctest 的两项测试均通过（core 0.02 s、API 2.54 s，合计约 2.57 s）；其中 C 核心测试为 31,097 checks / 0 failures，API 集成测试为 150 checks / 0 failures，数据库审计为 51 checks / 0 failures。完整日志在 docs/test_results/ 中，原始结果可由仓库脚本重复生成。')

    add_heading3(doc, '3.2.2  功能、边界与非法输入测试')
    add_body(doc, 'C 核心测试覆盖了并查集在不同合并顺序下的路径压缩与根一致性、小顶堆的 push/pop 排序性和比较计数、图的重复边/自环/非正成本拒绝、graph_validate 对非法不变量报错、Kruskal 与 Prim 在经典最小生成树上的总成本与边数、空图/单城市/非连通/等权图、以及 90 个随机图与枚举/暴力结果对照。随机对照同时检查两种算法总成本一致、选中边数等于 V−C、每个分量的边数等于该分量城市数减一；还测试了复制出的算法结果不随后续释放或重新计算而改变。边界/异常用例的典型结果如表 3-3 所示（API 测试与数据库审计中的具体断言见测试文件）。')
    add_table(doc, '表 3-3  典型边界与异常用例', ['编号', '场景 / 输入', '预期与依据', '实际结果'], [
        ['T-01', '空图（0 城市 0 道路）', '结果 empty，选边 0，成本 0，不报错；为空图特判。', 'C 核心与 API 均通过；不产生伪造的 MST。'],
        ['T-02', '单城市、无道路', '结果 trivial，选边 0，成本 0；存在 1 个连通分量。', '通过；Prim、Kruskal 均覆盖。'],
        ['T-03', '等权图（如 K4 全为 1）', '两算法总成本相同；边集可不同但都是合法 MST。', '总成本一致且有完整步骤；随机图对照通过。'],
        ['T-04', '非连通 10 城 / 12 路、2 分量', 'C=2，选边 n−C=8，成本 244.00，文案明确“不存在单棵 MST”。', 'Kruskal 与 Prim 均 244.00；分量成本 140.00 + 104.00。'],
        ['T-05', '重复/反向重复道路、自环', '同一无序对只允许一条；重复返回 409 ROAD_EXISTS，自环返回 400 字段 endpoints。', 'API 与 DB UNIQUE(a,b)、CHECK a<b 均拒绝；api 测试通过。'],
        ['T-06', '零/负成本、字符串成本、非法坐标、超长输入', '严格 JSON 解析，字段级 400/422；不得进入算法或造成溢出。', '返回字段 cost/x 等；DB CHECK 再次兜底；通过。'],
        ['T-07', '未知 id、错误方法、非 JSON、超大请求体、非本机 Origin/Host、路径穿越', '404 / 405 / 415 / 413 / 403 / 404 等统一 JSON 错误；安全头存在；不泄漏文件或密码。', '全部按设计返回；静态白名单只放行 5 个文件，穿越 404。'],
        ['T-08', '修改/删除城市与道路后再读旧运行', '旧 optimization_runs、run_components、run_edges 保持原样；旧图快照和选中边可读。', '删除临时城后旧运行仍为 13 城 / 26 道路、353.50 万元、含已删城；通过。'],
        ['T-09', '删除城市时道路删除失败（触发器注入）', '城市和关联道路都不应被删，数据库事务回滚，API 返回 500。', '注入后 API 500，城市与道路仍在；撤销触发器后删除成功。'],
        ['T-10', '重启服务、清空/恢复数据', '重启后城市、道路、运行记录、指纹保持不变；reset 回到 12/25/0；clear 后空图可优化。', 'API 重启测试、审计清理恢复均通过。'],
    ], [1.1, 2.4, 6.5, 4.5], aligns=['center', 'left', 'left', 'left'], font_size=8.5)
    add_body(doc, '浏览器端的人工验收覆盖了主要交互：在总览点击“重新优化网络”，得到 336.00 万元并新增两条运行；在网络图编辑中选择节点、查看检查器、添加城市、拖拽济南节点保存坐标（PATCH 成功将坐标更新）、删除城市并确认事务删除主要关联道路；在算法可视化中逐步/连续点击，确认步骤序号、已接纳/已拒绝数字、累计成本、理由文字与 SVG 高亮同步，暂停/继续/重置可用；在对比页切换两种选边拓扑，在历史页打开运行 #4 的快照，在数据管理页导入非连通样例、恢复连通样例并看到历史保留。图 3-1 至图 3-12 就是这些流程中的界面记录；为了验证故障路径，还用错误密码的临时配置看到 503 与全屏故障页面。')

    add_heading3(doc, '3.2.3  持久化、事务回滚与快照测试')
    add_body(doc, '持久化测试不只检查“数据能写进去”，还检查“失败时是否写了一半”和“成功之后是否被后续改动污染”。API 集成测试在同一个数据库上创建临时城市 TST 和一条关联道路，运行 both 得到 13 城 / 26 道路、353.50 万元的两次运行；随后删除 TST，验证当前图回到 12 城 / 25 道路，而该旧运行的详情仍返回 13 城 / 26 道路、353.50 万元且选中边中仍有“测试城”的名称；再次运行则得到 12 城的 336.00 万元，历史仍保留四条。测试还重启 citywire_server 进程，对比重启前后的城市/道路数量、图指纹和运行记录，确认数据确实在 MySQL 中而不只是内存中。')
    add_body(doc, '事务回滚验证使用数据库层真实故障注入：在有管理员权限的本地测试中临时创建触发器，使删除 roads 行的语句抛出 SQLSTATE 错误；然后通过 API DELETE 一个带有道路的临时城市。结果 API 返回 500（DB 错误），随后直接查询数据库，确认该城市和关联道路都仍然存在——说明删除城市的事务没有出现“道路删掉、城市留下”或相反的部分提交；然后删除触发器再执行同一删除操作，城市与道路都成功删除。保存运行的事务、样例替换的事务也用相同思路检查（run_edges 数量必须等于选中边数，run_components 成本之和与总成本一致，JSON 中步数等于步骤数组长度）。日志中的“51 checks, 0 failures”为本次审计的最终结果。')
    add_body(doc, '数据库审计还直接从 mysql 客户端检查了五张表的存储引擎均为 InnoDB、字符集属于 utf8mb4，检查了五条外键和级联语义：删除城市时 roads 的 ON DELETE CASCADE 与 optimization_runs.start_city_id 的 SET NULL 同时生效，而 run_edges 不因道路/城市删除而改变；改道路成本与备注后，旧 run_edges 的 cost 快照保持不变；插入非法道路（重复无序对、a≥b、非正成本、不存在城市）均被约束拒绝。测试之后执行 reset，DB 恢复为 12 城 / 25 路 / 0 条运行，供后续演示。')

    add_heading3(doc, '3.2.4  真实性能测试结果与分析')
    add_body(doc, '性能基准在独立的 C 程序中运行，不经过 HTTP 和数据库，也不开启步骤采集，避免序列化、SVG 和 SQL 的干扰。它生成两类图：稀疏图约 m=4n（n 为 100、250、500、1000、2000，m 分别为 400、1000、2000、4000、8000），稠密图接近完全图（n 为 40、80、120、160、200，m 分别为 780、3160、7140、12720、19900）。每个规模先用两算法各运行一次热身，再进行 7 次重复计时；每次重复交替“先 Kruskal”或“先 Prim”的顺序，以减少缓存/频率顺序偏差；取 7 次的中位数进行比较，图表中的误差线为中位数所在组的最小—最大范围。计时用 C 的 QueryPerformanceCounter（time_util.c），只覆盖 algorithm_run 的核心求解，关闭步骤记录；操作数和比较数来自算法自身计数器。')
    add_table(doc, '表 3-4  两算法真实耗时与中位耗时比（7 次重复，关闭步骤采集；单位 μs）', ['密度', 'n', 'm', 'Kruskal 中位', 'Prim 中位', 'Prim / Kruskal'], [
        ['稀疏', '100', '400', '12.000', '18.600', '1.550'],
        ['稀疏', '250', '1000', '35.300', '44.100', '1.249'],
        ['稀疏', '500', '2000', '201.700', '245.500', '1.217'],
        ['稀疏', '1000', '4000', '469.600', '546.100', '1.163'],
        ['稀疏', '2000', '8000', '1029.100', '1365.700', '1.327'],
        ['稠密', '40', '780', '22.300', '25.000', '1.121'],
        ['稠密', '80', '3160', '249.300', '140.900', '0.565'],
        ['稠密', '120', '7140', '766.700', '363.700', '0.474'],
        ['稠密', '160', '12720', '1408.100', '641.500', '0.456'],
        ['稠密', '200', '19900', '2436.400', '1270.600', '0.522'],
    ], [0.9, 0.8, 1.1, 2.4, 2.4, 2.0], aligns=['center', 'center', 'center', 'right', 'right', 'center'], font_size=9.2,
       note='注：完整 min–max、均值、操作数与比较数见 docs/performance/benchmark_summary.csv；70 行原始数据见 benchmark_raw.csv。时间单位微秒（μs）。')
    add_body(doc, '从表中可以读出三点。第一，所有 10 个规模上两种算法的总成本都相等，选边数都等于 n−1，说明性能测试所用的图也都是连通的，两个算法求解正确。第二，在约 4n 条边的稀疏图上，本实现下 Kruskal 的 5 个中位耗时都短于 Prim，Prim/Kruskal 在 1.163–1.550 之间；例如 n=2000、m=8000 时 Kruskal 约 1029.1 μs，Prim 约 1365.7 μs。这与稀疏图上 Kruskal 的排序规模相对可控、Prim 每条邻接边都需堆操作和比较的开销结构一致。第三，在稠密图上，n=40 时两者接近（22.3 对 25.0 μs，Kruskal 略快），从 n=80 起 Prim 明显更快：Prim/Kruskal 从 0.565 降至 0.456（n=160），在 n=200 时回到 0.522，说明优势随规模和内存/缓存效应并非严格单调；这些是实测现象，不应夸大为对任意图的“必胜”结论。')
    add_body(doc, '需要指出，以上比较的是 Kruskal 与本项目“邻接表 + 手写小顶堆 + 惰性删除”的 Prim 的具体实现；它不能替代理论复杂度，更不能推导成对所有 Prim 实现都成立的定理。理论上 Kruskal 为 O(E log E + E α(V))、本实现的 Prim 为 O(E log V)，二者都适合这个规模范围；在 n 到 200、m 到 19900 的实测范围内，排序与堆/缓存的实际常数差异使交叉点出现在稠密图 n=40 到 80 之间。若需要外推到更大图，应重新测量并考虑内存分配和缓存；图中的 min–max 范围也提醒我们单次计时受系统调度影响，因此本报告只展示真实中位数和范围，不编造“提速百分比”或把最小值当作典型值。')
    add_landscape_page_figures(doc, [(PERF / 'performance_time.png', '图 3-13  同一图数据下 Kruskal 与 Prim 的真实耗时随规模变化（7 次重复，误差线为最小–最大）', 21.2), (PERF / 'performance_ratio.png', '图 3-14  Prim 与 Kruskal 的中位耗时之比（<1 表示 Prim 更快）', 17.3)])

    add_heading3(doc, '3.2.5  测试结论、限制与可复现性')
    add_body(doc, '综上，本项目通过了 C 核心（31,097 checks）、REST API 集成（150 checks）、数据库审计（51 checks）和 CTest（2/2）等自动测试，并完成了六个页面的浏览器验收和 10 个规模、7 次重复的性能基线。测试中没有发现未修复的功能失败：两个算法在随机图和边界图上一致；非连通图能明确输出最小生成森林；重复边与各类非法输入被明确拒绝；旧快照不会被后续修改污染；数据库删除城市的部分失败确实回滚；错误密码的数据库会触发可理解的 503/全屏提示。')
    add_body(doc, '同时应诚实说明测试的范围和限制。第一，本次实际数据库是 MySQL 9.6.0，未在另一台 MySQL 8.0 实例上重新跑完整套测试；schema 和 Connector/C 用法按 8.0+ 兼容方式编写，但这只是设计声明。第二，只在 Windows 11、MSVC 19.51 上编译并运行过，没有单独验证 Linux/GCC 或其它编译器；CMake 中有非 MSVC 分支但未在本环境执行。第三，服务只监听本机且未启用 HTTPS，设计场景是单用户课程演示，没有做多用户并发编辑同一张图、互联网暴露和大规模压力测试；C 结构体容量上限 3000 城 / 20000 边，但基准最大只测到 200 城 / 19900 边。第四，真实耗时随机器、后台负载和内存状态波动，表 3-4 的中位数仅代表本机本次测量，不能作为普适性能承诺。以上限制不被“测试全部通过”所掩盖，后续可以在 Linux 容器、MySQL 8.0 和多用户并发场景下继续验证。')

    add_heading2(doc, '3.3  本章小结')
    add_body(doc, '本章把第 2 章的设计落实为可执行的 C17 / MySQL / 浏览器系统：工程用 CMake 分层构建，算法、步骤生成、数据库写入与前端渲染通过 REST/JSON 连接；界面截图展示了总览、编辑、Kruskal 与 Prim 回放、对比、非连通森林、历史快照、数据管理和数据库故障状态。测试按从核心到端到端的顺序给出可复核的检查和计数，并对性能作了真实计时：稀疏图本实现下 Kruskal 较快，稠密图在 n≥80 后 Prim 较快，但这一现象只对所述实现和实测范围作结论。下一章将记录项目组两位成员的设计心得与体会。')
