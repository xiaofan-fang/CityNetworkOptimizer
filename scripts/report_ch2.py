# -*- coding: utf-8 -*-
"""第 2 章 数据结构及算法。"""
from pathlib import Path
from report_lib import *
ROOT = Path(__file__).resolve().parents[1]
DIA = ROOT / 'docs' / 'diagrams'


def write(doc):
    add_heading1(doc, '第2章  数据结构及算法', page_break=True)
    add_body(doc, '本章说明系统“为什么这样分层”和“核心算法如何工作”。先从整体上给出设计思路、总体架构和一次优化的数据流；再依次定义图、并查集、小顶堆和算法步骤记录结构；然后描述 Kruskal、Prim、连通分量与最小生成森林的算法过程、复杂度及适用场景；最后给出数据库概念结构与快照设计。实现细节、界面和实际测试在第 3 章展开。')

    add_heading2(doc, '2.1  设计思路')
    add_body(doc, '系统采用“浏览器展示层—C17 本地后端—MySQL 持久化层”的三层结构。浏览器层只做展示和交互：显示页面、响应鼠标与键盘、用 SVG 画出城市与道路、按 JSON 中的步骤高亮边和节点；C17 后端是唯一的业务和算法核心：负责输入校验、建图、BFS 求连通分量、Kruskal 与 Prim 求解、步骤生成、指标统计、JSON 序列化和所有数据库访问；MySQL 保存当前图和历史运行。这样分层有两个直接好处：一是算法只实现一次，可视化展示的每一步都来自后端实际执行，不会出现“前端自己算的东西跟后端结果对不上”；二是历史快照和当前图可以分开，用户修改城市、道路不会改写以前的方案。')
    add_body(doc, '一次“优化”请求的处理链可以概括为：读取请求 → 校验 JSON 和参数 → 从 MySQL 读出当前城市和道路 → 构造 Graph 并执行 graph_validate → 计算图指纹 → 用 BFS 求出连通分量标签 C → 按 algorithm 字段调用 Kruskal 或 Prim（可指定 Prim 起点）→ 保存选中边、分量汇总、详细步骤和指标 → 在需要保存运行记录时，用一个事务写入 optimization_runs、run_components 和 run_edges → 把结果快照序列化为 JSON 返回浏览器。浏览器不重新计算 MST，只用返回的步骤和结果渲染。')
    add_body(doc, '核心数据结构围绕“索引化”和“步骤可回放”两点设计。Vertex 只保存编号、编码、名称、坐标、备注等顶点信息；Edge 保存边编号、两个顶点下标、成本、备注等边信息；算法内部用 0 到 n−1 的顶点下标和 0 到 m−1 的边下标访问数组，数据库主键通过 id 字段保留以追溯。Graph 同时保留顶点数组和边数组，邻接表按需构建，从而既适合 Kruskal 的全局边排序，也适合 Prim 的邻接扫描。所有结果对象采用动态数组，返回前把需要的内容复制到结果结构，再释放临时对象，确保步骤记录与结果相互独立、不随下一次计算改变。')
    add_body(doc, '为了在“正确”之外还能说明“为什么”，算法过程会记录两类可观测信息。一是算法执行的步骤流：初始状态、接纳边、拒绝边、松弛候选、选择节点、懒惰删除、分量完成和结束；每一步带唯一序号 seq、步骤类型、当前边或顶点、累计成本、已接纳数、已拒绝数和分量标签。二是可复核的性能指标：操作数、比较次数以及 QueryPerformanceCounter 测得的纳秒耗时。steps 的采集只用于 API 回放；性能基准显式传入 capture_steps=0 关闭步骤采集，使计时反映核心算法的开销而不是大量 JSON 和内存分配的干扰。')
    add_body(doc, '总体架构如图 2-1 所示。需要强调，架构图下方的职责边界不是口号，而是代码组织的实际约束：前端 app.js 中没有实现 Kruskal、Prim、并查集或小顶堆；所有算法顺序、选取边和拒绝理由都在 algorithms.c、dsu.c、minheap.c 中产生。')
    add_landscape_page_figures(doc, [(DIA / 'architecture.png', '图 2-1  系统总体架构：浏览器展示层 · C17 本地后端 · MySQL 持久化层', 25.8)])

    add_heading2(doc, '2.2  数据结构')
    add_heading3(doc, '2.2.1  图的表示与邻接表')
    add_body(doc, '图使用“顶点数组 + 边数组”表示，并辅以按需构建的邻接表。容量上限在 cw_common.h 中定义为 CW_MAX_CITIES=3000、CW_MAX_ROADS=20000；名称、备注、简介等字符串缓冲区按数据库 utf8mb4 的字节上限设置。边的端点统一规范为 u<v，graph_add_edge 会规范化无序端点并拒绝自环、非正成本、NaN/Infinity 以及同一无序城市对的重复边；graph_validate 进一步检查顶点 id 与编码/名称唯一、边下标、正权值等图不变量，保证传给算法的图满足前提。')
    add_code(doc, '''typedef struct { int id; char code[CW_CODE_CAP]; char name[CW_NAME_CAP]; double x, y; } Vertex;
typedef struct { int id; int u; int v; double cost; char note[CW_NOTE_CAP]; } Edge;
typedef struct { Vertex *vertices; int n, cap_vertices; Edge *edges; int m, cap_edges; } Graph;
typedef struct { int to; int edge_index; int next; } AdjArc;
typedef struct { int n; int *head; AdjArc *arcs; int arc_count; } AdjList;''', caption='代码 2-1  图的主要 C 结构（省略了宏定义与注释）')
    add_body(doc, '邻接表用“头数组 + 边弧数组”的链式结构存放每个顶点的邻接边：对无向图的每条边加入两条弧，分别从 u 指向 v、从 v 指向 u，弧中同时记录边的下标 edge_index。这样 Prim 从当前顶点扫描邻接边时，可在 O(deg(v)) 时间内访问每条邻接边，并通过边下标回到带成本的 Edge。Kruskal 则不需要邻接表，直接在边数组上建立索引数组 order，按 (cost,u,v,id) 升序归并排序后依次考察；两种算法不共享临时的中间数据，避免相互影响。')
    add_body(doc, '连通性判断由 graph_components 完成：用一个队列进行 BFS，按从 0 到 n−1 的次序任选未访问顶点作为新的分量起点，遍历其邻接表并标记同一个从 1 开始的分量号，最后返回分量数 C；labels_out 可以为每个顶点写出分量归属。Prim 也复用这份分量标签决定每完成一个分量后从哪里启动；Kruskal 结束时同样用 BFS 的 C 与并查集选中边数做一致性检查。图指纹 graph_fingerprint_u64 对顶点和边的关键字段做 64 位稳定哈希，序列化为 16 位十六进制字符串，前端用它判断“当前图是否等于某次运行时的图”，避免把旧图方案误当作当前图结果。')

    add_heading3(doc, '2.2.2  并查集')
    add_body(doc, 'Kruskal 需要快速回答“一条边的两个端点当前是否在同一个连通分量”，并能在接纳边后合并两个分量。DisjointSet 采用 parent 数组和 rank 数组：parent[i] 记录 i 的父结点，初始化时 parent[i]=i；rank[i] 记录按秩合并时树高的上界。find 使用路径压缩，沿 parent 找到根后将路径上所有结点直接指向根；union_roots 先按 rank 决定谁作为新根，rank 相等时合并后把 rank 加一，再把另一个根挂到新根下。find 和 union 的调用次数、父链修改次数由计数器记录，最终用于 operation_count 的计算与展示。')
    add_code(doc, '''int dsu_find(DisjointSet *dsu, int x) {
    dsu->find_calls++;
    int root = x;
    while (dsu->parent[root] != root) root = dsu->parent[root];
    while (dsu->parent[x] != x) {
        int next = dsu->parent[x];
        dsu->parent[x] = root; x = next;
    }
    return root;
}
int dsu_union_roots(DisjointSet *dsu, int root_a, int root_b) {
    if (root_a == root_b) return 0;
    if (dsu->rank[root_a] < dsu->rank[root_b]) { int t = root_a; root_a = root_b; root_b = t; }
    dsu->parent[root_b] = root_a;
    if (dsu->rank[root_a] == dsu->rank[root_b]) dsu->rank[root_a]++;
    return 1;
}''', caption='代码 2-2  并查集核心：路径压缩与按秩合并（节选）')
    add_body(doc, '路径压缩使后续查找近似常数时间，按秩合并保证树高为 O(log V)，两者合用后一次 Find 的均摊时间复杂度为 O(α(V))，其中 α 是反 Ackermann 函数，对任何实际可达到的 V 都不超过 4；并查集复杂度的经典分析见文献 [5][6]。并查集只维护连通性，不保存边的具体形状；Kruskal 选出的边由 SelectedEdge 数组按接纳顺序单独保存。')

    add_heading3(doc, '2.2.3  手写小顶堆')
    add_body(doc, 'Prim 的候选边需要不断取出最小成本元素，本项目没有调用 C 标准库的优先队列（C 也没有现成容器），而是实现了 MinHeap。堆元素 HeapItem 保存 cost、vertex、parent 和 edge_index；堆用可扩容的动态数组，比较器 item_less 先比较 cost，成本相等时按 vertex、edge_index、parent 依次决胜，保证相同输入得到确定顺序。push 把新元素放到末尾再上滤 sift_up；pop 取出堆顶，用末尾元素代替堆顶后下滤 sift_down。comparisons、swaps、pushes、pops 都由堆自身累计，供 Prim 汇总操作数和比较次数，所有比较和交换均真实发生，不是为了展示而虚增；堆排序和优先队列的经典讨论可参见 [7][8]。')
    add_code(doc, '''static int item_less(MinHeap *h, const HeapItem *a, const HeapItem *b) {
    h->comparisons++;
    if (a->cost != b->cost) return a->cost < b->cost;
    if (a->vertex != b->vertex) return a->vertex < b->vertex;
    if (a->edge_index != b->edge_index) return a->edge_index < b->edge_index;
    return a->parent < b->parent;
}
static void sift_down(MinHeap *h, size_t i) {
    for (;;) {
        size_t l = i * 2 + 1, r = l + 1, s = i;
        if (l < h->size && item_less(h, &h->items[l], &h->items[s])) s = l;
        if (r < h->size && item_less(h, &h->items[r], &h->items[s])) s = r;
        if (s == i) break;
        swap_items(h, i, s); i = s;
    }
}''', caption='代码 2-3  手写小顶堆的比较器与下滤（节选）')
    add_body(doc, 'Prim 没有采用“ decrease-key 修改堆中元素”的写法，而是采用惰性删除：每个顶点的 key（当前最低入边成本）和 parent_edge 保存在独立数组中，每次松弛把新的 (cost,vertex,parent,edge_index) 压入堆；弹出堆顶时，如果顶点已访问或弹出的成本不等于当前 key[v]，说明它是失效条目，记为 stale_pop / discard 后丢弃，继续弹下一次。这样堆中最多积累 O(E) 个条目，但每个条目最多进出一次；虽然堆中可能包含过时元素，正确性和复杂度界仍然成立。')

    add_heading3(doc, '2.2.4  结果、步骤与统计结构')
    add_body(doc, 'AlgoResult 保存一次算法的完整结果：算法类型、起点下标、n、m、是否连通、连通分量数、选中边数、总成本、elapsed_ns、结果类型与中文说明，以及 components（每个分量的城市数、选边数和成本）、vertex_component（顶点分量标签）、visit_order（Prim 访问顺序）、selected（按接纳顺序的选中边）和 steps。SelectedEdge 保存选择序号、边下标、两个端点、成本和所属分量；ComponentSummary 保存分量号、城市数、边数、总成本。AlgoStep 则是给浏览器回放的结构，保存 seq、type、相关边/顶点、edge_cost、cumulative_cost、accepted_count、rejected_count、reason 文字、每一步的 comp_labels 和 Prim 的 visited。')
    add_body(doc, '步骤类型分为八种：init（初始化）、accept（接纳）、reject（拒绝）、relax（松弛候选）、select（选择节点）、discard（惰性删除）、component_done（分量完成）和 finish（完成）。reason 文本由 C 端按当时的顶点名称、边成本和分量关系生成，例如“城市「枣庄」与「济宁」当前属于不同的连通分量，边成本 41.00 万元；接纳后合并两个分量，不会成环”。因此前端能显示与后端计算完全一致的解释，而不是显示事先写好的模板。步骤只在 capture_steps 非零时记录，所以同一个算法函数既能服务 API 回放，也能服务无步骤采集的性能基准。')
    add_body(doc, '主要 C 模块及职责汇总于表 2-1。表中所列均为 include/ 与 src/ 下的真实模块，调用关系为：api.c → algorithms.c → {graph.c, dsu.c, minheap.c}，api.c → db.c → MySQL；serialize.c 读取 AlgoResult 与 Graph 生成 JSON，api.c 再把 JSON 交给 HTTP 响应。')
    add_table(doc, '表 2-1  核心 C 模块与职责', ['模块', '关键结构 / 函数', '职责'], [
        ['graph.c / graph.h', 'Graph、Vertex、Edge、AdjList；graph_validate、adj_build、graph_components、graph_fingerprint。', '建图、边端点规范化、重复边与不变量校验；BFS 连通分量；邻接表；图指纹。'],
        ['dsu.c / dsu.h', 'DisjointSet；dsu_find、dsu_union_roots；find_calls 等计数。', 'Kruskal 的连通性判断与按秩合并；路径压缩；调用计数。'],
        ['minheap.c / minheap.h', 'HeapItem、MinHeap；minheap_push、minheap_pop、item_less、sift_up/down。', 'Prim 候选边小顶堆，动态扩容；比较、交换、Push/Pop 计数。'],
        ['algorithms.c / algorithms.h', 'AlgoResult、AlgoStep、SelectedEdge；algorithm_run。', 'Kruskal、Prim、最小生成森林、步骤记录、分量汇总、指标与计时。'],
        ['serialize.c / json.c / strbuf.c', 'serialize_result_json；JsonParser、StrBuf。', '输出结果快照 JSON；解析输入 JSON；动态字符串与 JSON 转义。'],
        ['db.c / config.c / sample_data.c', 'MYSQL_STMT 预编译、事务、快照读写、样例数据。', '连接 MySQL；5 张表 CRUD；事务保存运行/删除城市；配置与样例。'],
        ['api.c / main.c / Mongoose', 'REST 路由、校验、安全响应头、静态托管。', '本地 HTTP 服务、路由和统一错误；启动与端口选择；打开浏览器。'],
    ], [2.8, 5.0, 6.8], aligns=['left', 'left', 'left'], font_size=9.3)

    add_heading2(doc, '2.3  算法描述')
    add_body(doc, '本项目中 Kruskal 与 Prim 的输入都是经过 graph_validate 校验的 Graph，输出为 AlgoResult；空图、单城市和非连通图都按统一约定返回，而不是作为异常退出。下面先给出两个算法的执行步骤与正确性依据，再说明连通分量、最小生成森林和操作数口径。')

    add_heading3(doc, '2.3.1  Kruskal 算法')
    add_body(doc, 'Kruskal 的基本思想是“从小到大考察边，能接就接，成环就拒绝”。设 G=(V,E) 有 n 个顶点、m 条边，算法步骤如下：')
    add_body(doc, '① 对顶点建立并查集，每个顶点自成一个集合；② 建立边索引数组 order[0..m−1]，按 (cost,u,v,id) 升序做归并排序，并累计排序比较次数；③ 按 order 顺序取一条尚未考察的边 e=(u,v)，调用 find(u)、find(v)；④ 若 find(u)≠find(v)，则 e 是连接两个不同分量的最小边（在当前考察次序下），接纳 e，加入结果并把两个分量按秩合并；⑤ 若 find(u)=find(v)，则 e 的两端已经连通，接纳会成环，拒绝 e 并记录拒绝原因；⑥ 所有边考察完结束，用 BFS 得到连通分量数 C：C=1 时结果是单棵最小生成树，C>1 时结果是每个分量的最小生成树之并，即最小生成森林；⑦ 逐分量汇总城市数与边数，返回选中边、总成本、分量和步骤记录。Kruskal 的主循环与统计口径如代码 2-4 所示。')
    add_code(doc, '''for (int oi = 0; oi < g->m; oi++) {
    int ei = order[oi]; const Edge *e = &g->edges[ei];
    edge_exam++;
    int ru = dsu_find(&dsu, e->u), rv = dsu_find(&dsu, e->v);
    if (ru != rv) {
        dsu_union_roots(&dsu, ru, rv);
        cumulative += e->cost;
        res->selected[res->selected_count++] = (SelectedEdge){
            res->selected_count, ei, e->u, e->v, e->cost, 0 };
        /* 记录 STEP_ACCEPT 与合并后的分量标签（步骤文本略） */
    } else {
        rejected++;   /* 记录 STEP_REJECT：两端已连通，加入会成环 */
    }
}
res->operation_count = res->sort_comparisons + res->dsu_find_calls + edge_exam;
res->comparison_count = res->sort_comparisons;''', caption='代码 2-4  Kruskal 主循环与操作数统计（节选，省略错误处理与细节）')
    add_body(doc, '正确性依据：考虑算法当前的任意时刻，设已接纳边集为 A。若下一条最小边 e 的两端属于不同分量，则 e 横跨了这个分量切分，并且由于所有更小的边已被处理，它是横跨该切分的最小权边；由切分性质，e 属于某棵最小生成树。若 e 的两端已在同一分量，A 中已有连接两端的路径，加入 e 必成环，由环性质它不能属于任何最小生成树。因此每次接纳都保持“A 属于某棵 MST”的不变量，最终得到最小总成本；非连通时对每个分量各自成立。等权边可能导致多个不同的最小生成树，代码用 (cost,u,v,id) 的统一决胜确定地选出一个，不改变最小总成本 [1][3][4]。')
    add_body(doc, '复杂度：归并排序 O(m log m)；每条边最多两次 find，α(n) 的均摊复杂度，合并 O(α(n))；边遍历 O(m)。故时间 O(m log m + m α(n))，通常写作 O(E log E + E α(V))；空间 O(n+m)（边索引数组、顶点/边数组和结果数组）。本实现的 operation_count = 排序比较次数 + dsu_find 调用次数 + 考察边数；比较次数只计排序比较。该口径在界面和报告中明确标为“关键操作数（算法自定义口径）”，不能直接与 Prim 的数值当同一物理量比较。Kruskal 的优点是思路直观、只需按边排序即可处理非连通图，不需要从指定起点扩展；缺点是必须先知道所有边，稀疏图的排序代价也仍然存在。')

    add_heading3(doc, '2.3.2  Prim 算法')
    add_body(doc, 'Prim 的基本思想是“从一个起点长出一棵树”：维护已访问顶点集合 S，每次用当前最小的候选边把一个新顶点加入 S。设起点为 s，算法步骤如下：')
    add_body(doc, '① 初始化 key[v]=∞、parent_edge[v]=−1，key[s]=0；visited[s]=true，visit_order 记录 s，dist 的小顶堆清空；② 从当前顶点 cur 出发扫描邻接表；若邻接点 v 未访问且 e.cost<key[v]，则更新 key[v]、parent_edge[v]，把 (cost,v,cur,edge_index) 压入小顶堆，记为 STEP_RELAX；若 e.cost 不优于 key[v]，则标记拒绝；若邻接点已访问，则这条边不产生新顶点，也记录拒绝；③ 弹出堆顶最小候选 (cost,v,parent,edge_index)；如果 v 已访问或 cost≠key[v]，这是失效条目，记 discard（惰性删除）并继续弹；否则接纳该边：visited[v]=true，累计成本并加入结果，设置 cur=v，回到 ②；④ 当堆为空时，当前连通分量的生成树完成，记 component_done；若还有未访问顶点，选其中下标最小者作为新分量起点并重新初始化，继续求下一个分量；⑤ 所有分量完成，检查 C 与选中边数，输出 MST（C=1）或 MSF（C>1）及步骤和统计。Prim 的候选弹出、失效判断和接纳主循环见代码 2-5。')
    add_code(doc, '''for (;;) {
    /* 扫描 cur_vertex 的邻接边：若 e->cost < key[to]，松弛并 push；否则 reject
       具体循环与步骤文本从略 */
    HeapItem item;
    if (!minheap_pop(&ctx.heap, &item)) break;           /* 当前分量完成 */
    int v = item.vertex, ei = item.edge_index;
    if (visited[v] || item.cost != key[v]) {              /* 惰性删除 */
        res->stale_pops++; continue;
    }
    visited[v] = 1; res->visit_order[ctx.visited_count++] = v;
    ctx.cumulative += g->edges[ei].cost;
    res->selected[res->selected_count++] = (SelectedEdge){
        res->selected_count, ei, g->edges[ei].u, g->edges[ei].v, g->edges[ei].cost, c };
    cur_vertex = v;
}
res->operation_count = res->adjacency_scans + res->heap_pushes + res->heap_pops + res->relax_successes;
res->comparison_count = res->heap_comparisons + res->key_comparisons;''', caption='代码 2-5  Prim 候选弹出、惰性删除与操作数统计（节选，边扫描循环略）')
    add_body(doc, '正确性依据仍来自切分性质：在任一时刻，S 是已经访问的顶点集合，候选堆中的边恰好包含横跨 S 与 V−S 的低成本候选；选出的最小有效候选 (u,v)（u∈S，v∉S）是横跨该切分的最小权边，因此可以安全加入。失效条目只会被丢弃而不影响 key 的正确维护；当堆为空时，S 中已包含某连通分量的全部顶点，由归纳可知每个顶点在首次被接纳时都用了当时最低的跨切分成本。对于非连通图，每完成一个连通分量后重新从最小的未访问顶点启动 Prim，相当于对每个分量独立求解，其并集即为最小生成森林。等权候选由小顶堆的 (cost,vertex,edge_index,parent) 比较器确定顺序，与 Kruskal 可能选出不同但同成本的树；对比页面会如实显示“边集一致”或“总成本一致、边集不同”。')
    add_body(doc, '复杂度：每条无向边在邻接表中出现两次，每次扫描 O(1)，共 O(m)；每个顶点的每次 key 改进都会 push 一次，堆最多积累 O(m) 个条目；pop 时每条条目最多一次 O(log m)，因此总时间 O(m log m)=O(E log V)，空间 O(n+m)（邻接表、堆、访问数组和结果）。本实现的 operation_count=邻接表扫描次数+堆 Push 次数+堆 Pop 次数+成功松弛次数；comparison_count=堆比较次数+key 比较次数。可见两个算法的“关键操作数”定义不同，它们只用于解释各自的开销结构，不能当作同一指标的高低直接比较。')
    add_body(doc, '支持指定起点的意义在于：同一个连通图从不同顶点启动，Prim 访问顺序和候选堆的演化会不同，但最终总成本相同（可能选到不同的等权最小树）。实现时 start_index 由 API 传入，找不到指定城市就返回 422；未指定时使用顶点 0（按数据库 id 升序的第一个城市）。界面上 Prim 起点默认是济南并显示所有城市选项。')

    add_heading3(doc, '2.3.3  连通分量与最小生成森林')
    add_body(doc, '连通分量用独立的 BFS 计算：graph_components 先对每个未访问城市启动一次 BFS，按从 0 到 n−1 的顺序编号为 C1、C2、……；每个顶点的标签写入 vertex_component，分量数 C 返回给上层。这个步骤独立于 Kruskal、Prim，因此它是判断“是否有覆盖全部城市的单棵最小生成树”的唯一依据，避免只凭选中边数反推而误判。对于连通图，正确的最小生成树应满足 selected_count=n−1、component_count=1；对非连通图，应有 selected_count=n−C，且每个分量的边数为该分量的城市数减一；空图 n=0 和单城市 n=1 单独给出 trivial/empty 结果。')
    add_body(doc, '当 C>1 时，结果标记为 MSF，message 和界面显式写出“网络不连通：不存在覆盖全部城市的单棵最小生成树”。系统不会把森林谎称为树，也不会只输出其中一个分量：每个连通分量都有自己的最小生成树，分量汇总里列出包含城市、选边数、成本；全图总成本是各分量成本之和。对课程样例而言，10 城市 / 12 道路的非连通图有 2 个分量，分别选 5 条边（成本 140.00 万元）和 3 条边（成本 104.00 万元），全图 8 条边、244.00 万元；两个算法均给出这一结果。空图返回空选边集合，单城市不选边且总成本为 0，不进入死循环。')
    add_body(doc, '两种算法面对“重复边”也有一致的边界约定。由于道路的业务含义是“两个城市之间的唯一的候选通信线路”，schema、graph_add_edge、graph_validate 和 API 均规定：同一条无序城市对只能有一条道路，反向填写同一对城市会被规范化后判为重复并拒绝；自环则直接拒绝。这个约定在数据库层有 UNIQUE(city_a_id, city_b_id) 和 CHECK(city_a_id<city_b_id) 兜底，在测试中也有 409 ROAD_EXISTS 与 422 校验用例。算法内部仍通过 edge_index 和边数组下标区分边，不依赖“输入中一定没有平行边”来写循环；但本系统作为业务系统选择明确拒绝重复录入，而不是默默合并或重复计算。')

    add_heading3(doc, '2.3.4  复杂度、适用场景与稀疏/稠密差异')
    add_body(doc, '两个算法的复杂度与空间开销汇总于表 2-2。需要特别注意：教科书中的“Prim O(V²)”通常指邻接矩阵+每次线性选最小值的实现；本项目的 Prim 是邻接表+二叉小顶堆+惰性删除，复杂度为 O(E log V)。因此不能在报告中用 O(V²) 直接和本实现的实测结果对号入座；但可以从“排序 vs 堆操作”“稀疏 vs 稠密”的角度解释实际差异。')
    add_table(doc, '表 2-2  Kruskal 与 Prim（本实现）的复杂度及适用特点', ['项目', 'Kruskal：边排序 + 并查集', 'Prim：邻接表 + 手写小顶堆（惰性删除）'], [
        ['时间复杂度', 'O(E log E + E α(V))，常简写 O(E log E)', 'O(E log V)（每条边扫描一次，堆最多 O(E) 条目）'],
        ['空间复杂度', 'O(V + E)：图、边索引/临时数组、结果与 DSU', 'O(V + E)：图、邻接表（2E 条弧）、key/父边、堆与访问数组'],
        ['核心操作', '归并排序边索引；find 判定是否成环；按秩合并', '邻接扫描；key 比较与松弛；小顶堆 push/pop；失效候选惰性删除'],
        ['主要优点', '思路直观；只需边表；容易处理非连通图；适合稀疏、边数相对少的图', '不需要全局边排序；从指定起点逐步长出树；在合适实现与数据下对稠密图的扫描/排序结构更有利'],
        ['注意事项', '需要边数组和排序；稠密图排序 O(E log E) 的常数较大；使用 DSU 的 α(v) 很小但不能完全忽略', '需要邻接表；惰性删除使堆中可能有 O(E) 个过时条目；最好由实际测量说明相对表现'],
        ['正确性依据', '切分性质 + 环性质；每次接纳保持属于某棵 MST', '切分性质；选出最小有效跨切分候选；失效条目被安全丢弃'],
    ], [1.6, 6.1, 6.9], aligns=['center', 'left', 'left'], font_size=9.1)
    add_body(doc, '适用场景方面，Kruskal 以边为中心，实现简单、适合输入本来就是边列表或需要按边权处理的任务；当图较稀疏、E 与 V 同阶时，E log E 的排序规模较小，且边遍历的常数开销低。Prim 以顶点为中心，从指定起点扩展，天然适合与邻接表/邻接矩阵结合的稠密图，也适合要求“从某城市先接通”的场景；但在本实现中每条边需做邻接扫描并可能入堆，堆的 push/pop 和比较开销在稀疏图上会比简单排序大，因此不能先验认定某个算法在所有图上都更快。第 3 章的实测数据（3.2.4 节）正是对这个问题的直接回答：在本机、本实现和其他条件相同的基准里，稀疏图 Kruskal 的中位耗时更短，稠密图在较大规模时 Prim 的中位耗时更短；具体数值与量级见后文。')
    add_body(doc, '两个算法都只使用“贪心选择”而没有搜索所有生成树，正确性并不是“因为贪心总是对的”，而是因为每一步都有切分性质或环性质作保证；等权时可能产生不同边集，但最小总成本相同。报告同时在对比界面展示“成本一致 / 边集一致 / 边集不同”三种情况，并且不会把“同一总成本”错误地说成“选了完全相同的边”。')
    add_landscape_page_figures(doc, [(DIA / 'flowcharts.png', '图 2-2  Kruskal 与 Prim 算法流程：从输入图到 MST / MSF 的步骤', 24.6)])

    add_heading2(doc, '2.4  数据库概念结构与快照设计')
    add_body(doc, '持久化采用“当前图”和“历史运行”分离的设计。当前图由 cities 和 roads 两张表保存；每次优化写入 optimization_runs（一次运行的主记录，包括算法、图规模、连通性、总成本、耗时、操作数、比较次数、图指纹、结果 JSON 和创建时间），再用 run_components 保存每个连通分量的汇总（城市数、边数、成本），用 run_edges 保存按选择顺序排列的选中边快照（边下标、道路 id 快照、两端的 id/编码/名称快照、成本和分量）。E-R 关系如图 2-3 所示，五张表的主要职责见表 2-3。')
    add_landscape_page_figures(doc, [(DIA / 'er.png', '图 2-3  数据库 E-R 图：当前图与不可变历史快照', 25.8)])
    add_table(doc, '表 2-3  主要数据库表与职责', ['表名', '主键 / 关键约束', '职责与设计要点'], [
        ['cities', 'PK id；UNIQUE code、name；CHECK 坐标范围。', '当前城市：编码、名称、X/Y 绘图坐标、简介、创建/更新时间。'],
        ['roads', 'PK id；FK city_a_id、city_b_id → cities.id；UNIQUE(a,b)；CHECK a<b、cost>0。', '当前无向道路：两端城市、成本（万元）、备注；删除城市时关联道路级联删除，避免悬空边。'],
        ['optimization_runs', 'PK id；FK start_city_id → cities.id ON DELETE SET NULL；algorithm、created_at 索引。', '每次运行主记录：算法、起点与名称、n/m、连通性、分量数、选边数、总成本、耗时、指标、指纹、result_json、message、created_at。'],
        ['run_components', 'PK (run_id, component_no)；FK run_id → optimization_runs.id ON DELETE CASCADE。', '各连通分量汇总：城市数、边数、分量成本；便于 SQL 层面直接查询，不必解析 JSON。'],
        ['run_edges', 'PK id；FK run_id → optimization_runs.id ON DELETE CASCADE；UNIQUE(run_id, selection_order)。', '选中边快照：edge_index、road_id_snapshot、u/v 城市 id/编码/名称、成本、分量、创建时间。不设 city/road 外键。'],
    ], [2.5, 4.9, 7.2], aligns=['left', 'left', 'left'], font_size=8.9)
    add_body(doc, '为什么 run_edges 不对 cities/roads 建外键？因为历史方案的意义是“当时选了什么边、花了多少钱”。如果给 run_edges 的城市或道路字段加上引用外键，用户以后修改道路成本或删除城市时就可能触发级联删除或更新，历史快照会被悄悄改写。因此本设计让 run_edges 只保留 run_id 外键，断点、名称和价格都保存当时的快照值；删除一个城市会级联删除 roads 中的当前道路，也会把 optimization_runs.start_city_id 置为 NULL，但 start_city_name 和 result_json 中的图快照、历史选中边依然完整可读。read_run 接口正是从这些快照重新生成历史页面的地图、分量表和选中边表。这个设计的代价是存在一定冗余，但它换来了不可变性和删除后的可审计性。')
    add_body(doc, '完整性约束和事务：schema.sql（MySQL 8.0+ 的建表与约束语法参见 [13]）定义了 5 张 InnoDB 表、5 个外键、4 个唯一约束和 13 个 CHECK；字符集 utf8mb4、排序规则 utf8mb4_0900_ai_ci，能正确保存中文城市名和备注。删除城市时，db_delete_city 在事务中先删 roads 中的两端道路，再删 cities 记录，再提交；任何一条失败即 ROLLBACK。保存运行时，db_insert_run 在同一个事务中插入 optimization_runs 主记录、用 LAST_INSERT_ID() 取回 run id，再插 run_components 和 run_edges；中途失败则不会留下半条运行。重置/清空等管理操作也按需求使用事务。所有值（包括城市名、算法、时间、数值）均通过 MYSQL_STMT 的 MYSQL_BIND 绑定参数，不把用户输入拼进 SQL 字符串。')
    add_body(doc, '数据库字符集和 C 缓冲区之间也做了匹配：例如城市名最大 80 个字符按 utf8mb4 最多占 320 字节，而 C 结构体的 CW_NAME_CAP=241 能容纳常见中文名；名称长度、编码长度等同时由 API 业务校验、数据库 CHECK 和字符串长度上限兜底，避免超长输入导致截断或越界。对不在业务约定中的 Unicode、非法 JSON、NaN/Infinity 等，JSON 解析器和字段校验会返回 400/422 的明确错误，而不是带入算法。')

    add_heading2(doc, '2.5  本章小结')
    add_body(doc, '本章从分层设计、核心数据结构、两种最小生成树算法、连通分量和最小生成森林、数据库快照五个方面说明了系统的设计依据。关键选择有三点：算法只在 C17 实现并通过 AlgoStep 把真实步骤交给前端；Kruskal 使用动态边数组、自写归并排序和带统计的并查集，Prim 使用邻接表、手写小顶堆和惰性删除；当前图与历史快照分离，通过事务、外键和快照字段保证数据一致性。复杂度分析和适用场景为第 3 章的性能实测提供了理论参照；需要提醒的是，理论上的 O(E log E) 与 O(E log V) 不能脱离具体实现和输入密度直接比较，因此后文将用同一台机器、同一图数据、关闭步骤采集的实测数据来说明两算法的相对表现。')
