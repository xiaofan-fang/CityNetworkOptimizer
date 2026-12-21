# -*- coding: utf-8 -*-
"""Build the course-design report DOCX (before Word field update)."""
import sys, json
from pathlib import Path
from docx import Document
from docx.shared import Pt, Cm, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_LINE_SPACING, WD_TAB_ALIGNMENT, WD_TAB_LEADER
from docx.enum.section import WD_SECTION_START
from docx.oxml.ns import qn
from docx.oxml import OxmlElement
from report_lib import *
import report_ch1, report_ch2, report_ch3, report_ch4

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / 'docs'


def blank(doc, pts):
    p = doc.add_paragraph(style='Normal')
    clean_para(p, first_indent=False, line=None, before=0, after=0)
    pf = p.paragraph_format
    pf.line_spacing_rule = WD_LINE_SPACING.EXACTLY; pf.line_spacing = Pt(pts)
    return p


def borderless(table):
    tblPr = table._tbl.tblPr
    b = OxmlElement('w:tblBorders')
    for edge in ('top', 'left', 'bottom', 'right', 'insideH', 'insideV'):
        e = OxmlElement('w:' + edge); e.set(qn('w:val'), 'nil'); b.append(e)
    for child in list(tblPr):
        if child.tag in (qn('w:shd'), qn('w:tblLayout'), qn('w:tblCellMar'), qn('w:tblLook')):
            child.addprevious(b); break
    else:
        tblPr.append(b)


def cell_text(cell, text, size, bold=False, align=WD_ALIGN_PARAGRAPH.CENTER):
    p = cell.paragraphs[0]
    clean_para(p, first_indent=False, line=None, align=align, before=0, after=0)
    p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
    add_runs(p, text, size=size, bold_default=bold)


def cover(doc):
    sec = doc.sections[0]
    setup_section(sec, landscape=False)
    setup_footer(sec, page_number=False)
    # School logo from the original template
    p = doc.add_paragraph(style='Normal')
    clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.LEFT, before=0, after=0)
    p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
    p.add_run().add_picture(str(DOCS / 'assets' / 'image1.jpeg'), width=Cm(3.25))
    blank(doc, 8)
    p = doc.add_paragraph(style='Normal'); clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.CENTER, before=0, after=0)
    r = p.add_run('青岛理工大学'); set_run_font(r, cn='华文行楷', latin='华文行楷', size=42, bold=False, color=BLACK)
    r.font.name = '华文行楷'; r._element.get_or_add_rPr().rFonts.set(qn('w:eastAsia'), '华文行楷')
    p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
    p = doc.add_paragraph(style='Normal'); clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.CENTER, before=14, after=0)
    r = p.add_run('《数据结构与算法分析课程设计》报告'); set_run_font(r, size=18, bold=True)
    p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
    blank(doc, 30)
    p = doc.add_paragraph(style='Normal'); clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.CENTER, before=0, after=2)
    r = p.add_run('项 目 题 目'); set_run_font(r, size=17, bold=True)
    for text in ['基于最小生成树的', '城市通信网络布线优化系统']:
        p = doc.add_paragraph(style='Normal'); clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.CENTER, before=2, after=2)
        r = p.add_run(text); set_run_font(r, size=24, bold=True)
        p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
    blank(doc, 42)
    p = doc.add_paragraph(style='Normal'); clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.LEFT, before=0, after=4)
    p.paragraph_format.left_indent = Cm(1.0)
    r = p.add_run('项目组成员：'); set_run_font(r, size=15, bold=True)
    # member table (borderless): 学号 | 姓名
    tbl = doc.add_table(rows=3, cols=2); tbl.alignment = 1; tbl.autofit = False
    borderless(tbl)
    widths = [5.6, 4.2]
    for ri, row in enumerate(tbl.rows):
        for ci, cell in enumerate(row.cells):
            cell.width = Cm(widths[ci]); set_cell_margins(cell, 25, 40, 25, 40)
            cell_text(cell, ('学号', '姓名')[ci] if ri == 0 else (['[[【待填写】]]', '房长坤'] if ri == 1 else ['[[【待填写】]]', '邱昊'])[ci], 12 if ri == 0 else 15, bold=(ri == 0))
    for ci, w in enumerate(widths):
        tbl.columns[ci].width = Cm(w)
    blank(doc, 50)
    # cover information table
    info = [('院（系）：', '[[【待填写】]]'), ('专    业：', '网络空间安全'), ('起迄日期：', '2026.12.21 至 2026.12.25'), ('设计地点：', '信控楼 212'), ('指导教师：', '[[【待填写】]]')]
    tbl = doc.add_table(rows=5, cols=2); tbl.alignment = 1; tbl.autofit = False
    set_table_borders(tbl, '6A7A82', 5)
    for ri, (k, v) in enumerate(info):
        c0, c1 = tbl.cell(ri, 0), tbl.cell(ri, 1)
        c0.width = Cm(3.05); c1.width = Cm(9.4)
        c0.vertical_alignment = 1; c1.vertical_alignment = 1
        set_cell_margins(c0, 95, 60, 95, 60); set_cell_margins(c1, 95, 100, 95, 100)
        cell_text(c0, k, 11.5)
        cell_text(c1, v, 11.5)
    for ci, w in enumerate([3.05, 9.4]):
        tbl.columns[ci].width = Cm(w)


def toc_page(doc):
    sec = doc.add_section(WD_SECTION_START.NEW_PAGE)
    setup_section(sec, landscape=False); clear_page_number_start(sec); setup_footer(sec, page_number=False)
    p = doc.add_paragraph(style='Normal')
    clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.CENTER, before=0, after=4)
    r = p.add_run('目  录'); set_run_font(r, size=15, bold=True)
    p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
    entries_path = ROOT / 'build' / 'toc_entries.json'
    if entries_path.exists():
        entries = json.loads(entries_path.read_text(encoding='utf-8'))
        for e in entries:
            p = doc.add_paragraph(style='Normal')
            clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.LEFT, before=0, after=0)
            pf = p.paragraph_format
            pf.line_spacing_rule = WD_LINE_SPACING.MULTIPLE
            pf.line_spacing = 2.0
            pf.left_indent = Cm(0.85) if e['level'] == 2 else Cm(0)
            pf.tab_stops.add_tab_stop(Cm(14.45), WD_TAB_ALIGNMENT.RIGHT, WD_TAB_LEADER.DOTS)
            r = p.add_run(str(e['text']) + '\t' + str(e['page']))
            set_run_font(r, cn='宋体', size=12)
    else:
        p = doc.add_paragraph(style='Normal')
        clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.LEFT, before=0, after=0)
        add_toc_field(p)
    return sec


def main(out_path):
    doc = Document()
    configure_styles(doc)
    cover(doc)
    toc_page(doc)
    # main body starts in a fresh section, page numbering restarts at 1
    sec = doc.add_section(WD_SECTION_START.NEW_PAGE)
    setup_section(sec, landscape=False); clear_page_number_start(sec); set_page_number_start(sec, 1); setup_footer(sec, page_number=True)
    report_ch1.write(doc)
    report_ch2.write(doc)
    report_ch3.write(doc)
    report_ch4.write(doc)
    cp = doc.core_properties
    cp.title = '基于最小生成树的城市通信网络布线优化系统 — 数据结构与算法分析课程设计报告'
    cp.author = '房长坤、邱昊'
    cp.subject = '数据结构与算法分析课程设计（青岛理工大学，网络空间安全）'
    cp.keywords = '最小生成树; Kruskal; Prim; 并查集; 小顶堆; 城市通信网络; MySQL; C17'
    cp.comments = '课程设计报告；含待填写项与待本人确认的个人心得初稿，详见 docs/待填写与待确认信息.md。'
    out_path = Path(out_path); out_path.parent.mkdir(parents=True, exist_ok=True)
    doc.save(str(out_path))
    print('saved', out_path)


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else str(ROOT / 'build' / 'report_source.docx')
    main(out)
