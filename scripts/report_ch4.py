# -*- coding: utf-8 -*-
"""第 4 章心得、参考文献与评语表。"""
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.enum.table import WD_TABLE_ALIGNMENT, WD_ALIGN_VERTICAL
from docx.shared import Pt, Cm
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from report_lib import *
from docx.shared import RGBColor

REFS = [
    'Kruskal J B. On the shortest spanning subtree of a graph and the traveling salesman problem[J]. Proceedings of the American Mathematical Society, 1956, 7(1): 48-50. DOI: 10.1090/S0002-9939-1956-0078686-7.',
    'Prim R C. Shortest connection networks and some generalizations[J]. The Bell System Technical Journal, 1957, 36(6): 1389-1401. DOI: 10.1002/j.1538-7305.1957.tb01515.x.',
    'Diestel R. Graph Theory[M]. 6th ed. Berlin: Springer, 2025. DOI: 10.1007/978-3-662-70107-2.',
    'Cormen T H, Leiserson C E, Rivest R L, et al. Introduction to Algorithms[M]. 4th ed. Cambridge, MA: MIT Press, 2022. ISBN 978-0-262-04630-5.',
    'Tarjan R E. Efficiency of a good but not linear set union algorithm[J]. Journal of the ACM, 1975, 22(2): 215-225. DOI: 10.1145/321879.321884.',
    'Tarjan R E, van Leeuwen J. Worst-case analysis of set union algorithms[J]. Journal of the ACM, 1984, 31(2): 245-281. DOI: 10.1145/62.2160.',
    'Williams J W J. Algorithm 232: Heapsort[J]. Communications of the ACM, 1964, 7(6): 347-348. DOI: 10.1145/512274.3734138.',
    'Fredman M L, Tarjan R E. Fibonacci heaps and their uses in improved network optimization algorithms[J]. Journal of the ACM, 1987, 34(3): 596-615. DOI: 10.1145/28869.28874.',
    'Halim S. VisuAlgo – Visualising Data Structures and Algorithms Through Animation[J]. Olympiads in Informatics, 2015, 9: 243-245. DOI: 10.15388/ioi.2015.20.',
    '石峰, 宁为, 李敏, 等. 可视化视阈下的算法分析与设计课程翻转教学探索[J]. 计算机教育, 2024(2): 169-172+176. DOI: 10.16512/j.cnki.jsjjy.2024.02.018.',
    '熊小华, 宁爱兵, 马良. 基于降阶的最小生成树快速算法[J]. 计算机应用研究, 2010, 27(6): 2051-2053. DOI: 10.3969/j.issn.1001-3695.2010.06.015.',
    '严蔚敏, 李冬梅, 吴伟民. 数据结构（C语言版）[M]. 2版. 北京: 人民邮电出版社, 2015. ISBN 978-7-115-37950-4.',
    'Oracle Corporation. MySQL 8.0 Reference Manual[EB/OL]. https://dev.mysql.com/doc/refman/8.0/en/, 2026-12-21.',
    'Cesanta Software Limited. Mongoose: Embedded Web Server and Networking Library, version 7.20[CP/OL]. https://github.com/cesanta/mongoose, 2026-12-21.',
]


def write(doc):
    add_heading1(doc, '第4章  设计心得与体会', page_break=True)
    add_body(doc, '本章由两位成员分别记录参与本课程设计的心得与体会。内容依据本项目实际完成的需求分析、编码、联调、测试和报告工作整理，重点说明遇到的问题、解决过程、收获和不足。')

    add_heading2(doc, '4.1  房长坤（组长）')
    add_body(doc, '作为组长，我主要负责总体架构与接口约定、数据库表结构和事务设计，以及 Kruskal、并查集、归并排序相关的 C 核心实现和单元测试，同时参与前端联调、测试复核和报告统稿。刚开始我以为最小生成树只要把教材中的算法抄一遍就能完成，真正动手后才发现工程难点在边界和一致性：空图、单城市、非连通图、等权边、重复道路，以及“旧快照会不会被后来的删除改坏”，每一项都需要明确的数据结构和测试来回答，不能只看样例数据能否输出一个数字。')
    add_body(doc, '在算法部分，给 Kruskal 写并查集让我对“路径压缩”和“按秩合并”从会做题变成会实现。只看伪代码时觉得 find 很简单，但真正写 C 循环时要处理压缩路径时的 next 指针、统计调用次数、维护 rank，还要让合并前后的分量标签能够被步骤记录正确引用。我们没有只比较总成本，而是同时断言边数等于 n−C、每个分量的边数等于城市数减一、两条算法在随机图上总成本一致，用这些不变量检验实现，而不是只挑一个已知答案的样例。')
    add_body(doc, '数据库部分印象最深的是快照设计。一开始只想着把结果放进 JSON，后来意识到如果 run_edges 通过外键跟着 cities、roads 变化，用户删除一个城市就会破坏历史方案。我们最终把当前图与运行快照分开：快照表只保留 run_id 外键，端点、编码、名称、成本都保存当时的取值；删除城市时一边用事务级联删除当前道路，一边保留历史选边。为了让这个结论可验证，我还用触发器注入删除失败，确认事务能回滚、不会留下“有道路没城市”的半成品，再撤销触发器验证正常删除。这些测试让我认识到，数据一致性和算法正确性一样重要。')
    add_body(doc, '这次项目也让我看到自己的不足：一是早期对性能测试的设计不够认真，界面上的毫秒数包含步骤采集和序列化，不能拿来说 Kruskal 一定比 Prim 快；后来才把基准程序独立出来、关闭步骤采集，用 7 次重复和交替顺序得到可信一些的中位数。二是对“跨平台”和“MySQL 8.0”没有实际验证，报告里只能作为设计目标而不是事实陈述。今后我会更注意把“实现了”与“已验证”分开写，也会更早地把测试和接口约定放到前面。感谢邱昊在 Prim、前端和测试中的配合，很多问题是在互相审查和联调时才发现和修正的。')

    add_heading2(doc, '4.2  邱昊')
    add_body(doc, '我主要负责 Prim、邻接表、手写小顶堆、算法步骤记录，以及六个页面的前端实现和前后端联调，同时参与 REST API 集成测试和数据库审计。此前我在课堂上学习 Prim 时只记住了“每次选最小边”的结论，这次真正用 C 写出来，才知道邻接表的构造、key 的维护和候选堆的处理必须配套：什么条件下更新 key、什么时候把边压入堆、堆顶的旧条目如何判断为失效，任何一处疏漏都会让成本或步骤不对。')
    add_body(doc, '小顶堆的惰性删除是我花时间最多的部分。如果每次松弛都修改堆中元素，就需要找到元素在堆里的位置；我们选择了不修改堆，而是每次 key 变小时压入新条目，弹出时用 visited[v] 或 cost != key[v] 判断它是否已过期，过期就丢弃并记一条 discard。这样堆里可能积累 O(E) 个条目，但实现更简单，也不会因为“改堆中元素”引发出错。为了证明自己理解了这个机制，我在步骤文字里把每一步更新前后的 key、堆顶为什么失效写清楚，前端回放时就能看到“当前边、候选边、已访问节点”的变化，而不是只有两个数字。')
    add_body(doc, '前端部分开始时我以为“把结果画出来”很简单，实际联调时遇到很多状态同步问题：切换 Kruskal / Prim、切换起点、切换当前图后，上一次的结果和步骤不能继续显示；历史页的图是快照，不能拿当前城市的坐标来重画；拖拽节点后要 PATCH 保存坐标并重新读取当前图，否则接下来的优化仍用旧坐标。我们逐步明确“当前图指纹”和“运行记录的 graph_fingerprint”比较的规则，当前图变了就提示重新运行，而不把旧树直接贴在新图上。前端还用 textContent 渲染用户填写的名称和备注，避免把用户输入当 HTML 插入。')
    add_body(doc, '这次实践让我对“可视化”的作用有了新的认识：算法动画不是为了好看，而是把 C 端真实产生的步骤——接纳、拒绝、松弛、失效删除——解释给使用者看，帮助我们发现以前只看结果时看不到的问题。做性能测试时，我也改变了“稠密图 Prim 一定快、稀疏图 Kruskal 一定快”的简单预期：大 O 只给增长趋势，实际快慢还受排序实现、堆操作、内存访问和缓存影响；因此报告只陈述本机、本实现、所测数据范围内的真实中位数，并注明噪声和波动。我的不足是测试移动端体验和更极端的大图还不够，后续我会继续补上这些验证，并更习惯在任何结论前先问“证据是什么”。')

    p = doc.add_paragraph(style='TableNote')
    p.add_run('说明：以上两节为依据本项目实际分工整理的个人心得初稿，请两位成员本人核阅、补充真实体验后定稿。')

    add_heading1(doc, '参考文献', page_break=True)
    for i, ref in enumerate(REFS, 1):
        p = doc.add_paragraph(style='Normal')
        clean_para(p, first_indent=False, line=18.0, align=WD_ALIGN_PARAGRAPH.LEFT, before=0, after=3)
        p.paragraph_format.left_indent = Cm(0.85)
        p.paragraph_format.first_line_indent = Cm(-0.85)
        add_runs(p, '[%d] %s' % (i, ref), size=10.5)

    # ---- 评语表：单独一页，保留评分项，不填分数 ----
    doc.add_page_break()
    p = doc.add_paragraph(style='Normal')
    clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.CENTER, before=0, after=10)
    r = p.add_run('评语表'); set_run_font(r, size=18, bold=True)
    rows = [
        ('考核依据', '建议分值', '考核/评分细则', '评分'),
        ('设计实现过程', '50', '选题安排、搜集资料、数据调研、实际问题的分析抽象：考查学生独立查阅有关文献，综合、收集和正确利用各种信息进行对实际问题进行分析与抽象，从而确定所用算法和模型的能力。（15分）', ''),
        ('设计实现过程', '50', '需求分析和功能设计：考察基本算法设计和小型系统设计的能力，基本算法有一定的创意，设计方案先进。（15分）', ''),
        ('设计实现过程', '50', '算法和系统实现：熟练使用现代软件技术和工具编写程序，实现基本算法和小型系统模型，软件可靠性好，采用的技术和工具先进。（20分）', ''),
        ('课程设计报告', '20', '项目文档及报告：整体方案设计描述；报告条理清晰、文笔通顺，格式正确。', ''),
        ('团队分工与合作情况', '10', '团队合作能力：具备良好的人际交往能力和沟通技巧，团队合作和组织管理能力，能够在多学科背景下的团队中承担个体、团队成员以及负责人的角色，适应工作环境和人际关系的变化。', ''),
        ('答辩', '20', '答辩表现：进行小型系统的演示及答辩，按个人进行基础算法的运行及答辩，考查学生回答问题的正确性、思辨能力，学生能对自己的程序面对教师提问并能熟练地解释清楚。', ''),
    ]
    table = doc.add_table(rows=7, cols=4)
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    table.autofit = False
    set_table_borders(table, '8DA6B2', 5)
    widths = [2.2, 1.2, 10.0, 1.2]
    for ri, row in enumerate(rows):
        no_split(table.rows[ri])
        for ci, cell in enumerate(table.rows[ri].cells):
            cell.width = Cm(widths[ci]); cell.vertical_alignment = WD_ALIGN_VERTICAL.CENTER; set_cell_margins(cell, 60, 80, 60, 80)
            p = cell.paragraphs[0]
            clean_para(p, first_indent=False, line=None, align=(WD_ALIGN_PARAGRAPH.CENTER if ri == 0 or ci in (1, 3) else WD_ALIGN_PARAGRAPH.LEFT), before=0, after=0)
            p.paragraph_format.line_spacing_rule = 1; p.paragraph_format.line_spacing = 1.0
    # headers
    for ci, h in enumerate(rows[0]):
        cell = table.cell(0, ci)
        add_runs(cell.paragraphs[0], h, size=11, bold_default=True)
        shade_cell(cell, 'E6F4F0')
    # fill all body first
    for ri in range(1, 7):
        for ci in range(4):
            if ri <= 3 and ci in (0, 1, 3):
                continue
            add_runs(table.cell(ri, ci).paragraphs[0], rows[ri][ci], size=10.3)
    # merged cells: group the first three rows for columns 0,1,3
    for ci, text in [(0, '设计实现过程'), (1, '50'), (3, '')]:
        merged = table.cell(1, ci).merge(table.cell(3, ci))
        # after merge, keep only first paragraph
        for extra in list(merged.paragraphs)[1:]:
            extra._element.getparent().remove(extra._element)
        p = merged.paragraphs[0]
        for rr in list(p.runs):
            rr._element.getparent().remove(rr._element)
        add_runs(p, text, size=10.6, bold_default=(ci in (0, 1)))
    mark_header_row(table.rows[0])
    for ci, w in enumerate(widths):
        table.columns[ci].width = Cm(w)

    p = doc.add_paragraph(style='Normal')
    clean_para(p, first_indent=False, line=20.0, align=WD_ALIGN_PARAGRAPH.LEFT, before=24, after=0)
    r = p.add_run('指导教师签字：________________________')
    set_run_font(r, size=12)
    p2 = doc.add_paragraph(style='Normal'); clean_para(p2, first_indent=False, line=20.0, align=WD_ALIGN_PARAGRAPH.LEFT, before=8, after=0)
    r = p2.add_run('年        月        日'); set_run_font(r, size=12)
    p2.paragraph_format.left_indent = Cm(9.5)
