# -*- coding: utf-8 -*-
"""Reusable Word report formatting helpers (python-docx)."""
from pathlib import Path
from docx import Document
from docx.shared import Pt, Cm, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_LINE_SPACING
from docx.enum.section import WD_SECTION_START, WD_ORIENT
from docx.enum.table import WD_TABLE_ALIGNMENT, WD_ALIGN_VERTICAL
from docx.oxml.ns import qn
from docx.oxml import OxmlElement

BLACK = RGBColor(0, 0, 0)
RED = RGBColor(0xB8, 0x1E, 0x2C)
TEAL = RGBColor(0x08, 0x6F, 0x62)
GRAY = RGBColor(0x60, 0x78, 0x87)
WHITE = RGBColor(0xFF, 0xFF, 0xFF)


def set_run_font(run, cn='宋体', latin='Times New Roman', size=None, bold=None, color=None):
    run.font.name = latin
    rPr = run._element.get_or_add_rPr()
    rFonts = rPr.find(qn('w:rFonts'))
    if rFonts is None:
        rFonts = OxmlElement('w:rFonts'); rPr.insert(0, rFonts)
    rFonts.set(qn('w:ascii'), latin); rFonts.set(qn('w:hAnsi'), latin); rFonts.set(qn('w:eastAsia'), cn)
    if size is not None:
        run.font.size = Pt(size)
    if bold is not None:
        run.font.bold = bold
    if color is not None:
        run.font.color.rgb = color


def clean_para(p, first_indent=True, line=20.0, align=None, before=0.0, after=0.0, keep_next=False, keep_together=False):
    pf = p.paragraph_format
    pf.first_line_indent = Pt(24) if first_indent else Pt(0)
    if line is not None:
        pf.line_spacing_rule = WD_LINE_SPACING.EXACTLY
        pf.line_spacing = Pt(line)
    pf.space_before = Pt(before); pf.space_after = Pt(after)
    if align is not None:
        pf.alignment = align
    pf.keep_with_next = keep_next
    pf.keep_together = keep_together
    return p


def add_runs(paragraph, text, size=None, cn='宋体', latin='Times New Roman', color=None, bold_default=False):
    """Add text supporting **bold** and [[red]] markers (not regex-heavy)."""
    # first split on red markers, then bold
    parts = text.split('[[')
    segments = []
    for i, part in enumerate(parts):
        if i == 0:
            segments.append((part, False))
        else:
            if ']]' in part:
                r, rest = part.split(']]', 1)
                segments.append((r, True)); segments.append((rest, False))
            else:
                segments.append((part, True))
    for seg, red in segments:
        for j, s in enumerate(seg.split('**')):
            if not s:
                continue
            run = paragraph.add_run(s)
            set_run_font(run, cn=cn, latin=latin, size=size, bold=(j % 2 == 1) or (bold_default and j % 2 == 0) or (red and j % 2 == 0), color=RED if red else color)
    return paragraph


def setup_section(sec, landscape=False):
    sec.orientation = WD_ORIENT.LANDSCAPE if landscape else WD_ORIENT.PORTRAIT
    if landscape:
        sec.page_width = Cm(29.7); sec.page_height = Cm(21.0)
        sec.left_margin = Cm(2.0); sec.right_margin = Cm(2.0)
        sec.top_margin = Cm(1.25); sec.bottom_margin = Cm(1.2)
        sec.header_distance = Cm(0.5); sec.footer_distance = Cm(0.65)
    else:
        sec.page_width = Cm(21.0); sec.page_height = Cm(29.7)
        sec.left_margin = Cm(3.17); sec.right_margin = Cm(3.17)
        sec.top_margin = Cm(2.54); sec.bottom_margin = Cm(2.54)
        sec.header_distance = Cm(1.5); sec.footer_distance = Cm(1.75)
    return sec


def add_page_field(paragraph, placeholder='1', size=9, cn='宋体'):
    def fr():
        r = paragraph.add_run(); set_run_font(r, cn=cn, size=size); return r
    r = fr(); e = OxmlElement('w:fldChar'); e.set(qn('w:fldCharType'), 'begin'); r._r.append(e)
    r = fr(); e = OxmlElement('w:instrText'); e.set(qn('xml:space'), 'preserve'); e.text = ' PAGE '; r._r.append(e)
    r = fr(); e = OxmlElement('w:fldChar'); e.set(qn('w:fldCharType'), 'separate'); r._r.append(e)
    r = paragraph.add_run(placeholder); set_run_font(r, cn=cn, size=size)
    r = fr(); e = OxmlElement('w:fldChar'); e.set(qn('w:fldCharType'), 'end'); r._r.append(e)


def add_toc_field(paragraph):
    def fr():
        r = paragraph.add_run(); set_run_font(r, cn='宋体', size=12); return r
    r = fr(); e = OxmlElement('w:fldChar'); e.set(qn('w:fldCharType'), 'begin'); r._r.append(e)
    r = fr(); e = OxmlElement('w:instrText'); e.set(qn('xml:space'), 'preserve'); e.text = ' TOC \\o "1-2" \\h \\z \\u '; r._r.append(e)
    r = fr(); e = OxmlElement('w:fldChar'); e.set(qn('w:fldCharType'), 'separate'); r._r.append(e)
    r = paragraph.add_run('目录将在打开 Word 文档时自动生成；若未自动更新，请右键目录并选择“更新域”。')
    set_run_font(r, cn='宋体', size=12)
    r = fr(); e = OxmlElement('w:fldChar'); e.set(qn('w:fldCharType'), 'end'); r._r.append(e)


def setup_footer(sec, page_number=False):
    footer = sec.footer
    footer.is_linked_to_previous = False
    p = footer.paragraphs[0]
    for r in list(p.runs):
        r._element.getparent().remove(r._element)
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    pf = p.paragraph_format; pf.first_line_indent = Pt(0); pf.space_before = Pt(0); pf.space_after = Pt(0)
    if page_number:
        r = p.add_run('第 '); set_run_font(r, size=9)
        add_page_field(p, '1', 9)
        r = p.add_run(' 页'); set_run_font(r, size=9)
    # empty header
    header = sec.header
    header.is_linked_to_previous = False
    hp = header.paragraphs[0]
    for r in list(hp.runs):
        r._element.getparent().remove(r._element)


def set_page_number_start(sec, start=1):
    sectPr = sec._sectPr
    for el in sectPr.findall(qn('w:pgNumType')):
        sectPr.remove(el)
    pg = OxmlElement('w:pgNumType'); pg.set(qn('w:start'), str(start))
    cols = sectPr.find(qn('w:cols'))
    if cols is not None:
        cols.addprevious(pg)
    else:
        sectPr.append(pg)


def clear_page_number_start(sec):
    sectPr = sec._sectPr
    for el in sectPr.findall(qn('w:pgNumType')):
        sectPr.remove(el)


def add_heading1(doc, text, page_break=True):
    p = doc.add_paragraph(style='Heading 1')
    p.paragraph_format.page_break_before = bool(page_break)
    p.add_run(text)
    return p


def add_heading2(doc, text):
    p = doc.add_paragraph(style='Heading 2')
    p.add_run(text)
    return p


def add_heading3(doc, text):
    p = doc.add_paragraph(style='Heading 3')
    p.add_run(text)
    return p


def add_body(doc, text, first_indent=True, keep_next=False):
    p = doc.add_paragraph(style='Normal')
    clean_para(p, first_indent=first_indent, line=20.0, align=WD_ALIGN_PARAGRAPH.JUSTIFY, keep_next=keep_next)
    add_runs(p, text)
    return p


def add_center(doc, text, size=12, bold=False, before=0, after=0, line=20):
    p = doc.add_paragraph(style='Normal')
    clean_para(p, first_indent=False, line=line, align=WD_ALIGN_PARAGRAPH.CENTER, before=before, after=after)
    add_runs(p, text, size=size, bold_default=bold)
    return p


def add_code(doc, text, caption=None):
    if caption:
        p = doc.add_paragraph(style='TableCaption')
        p.add_run(caption)
    p = doc.add_paragraph(style='Normal')
    clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.LEFT, before=3, after=5, keep_together=False)
    pf = p.paragraph_format; pf.left_indent = Pt(4); pf.line_spacing_rule = WD_LINE_SPACING.SINGLE; pf.line_spacing = 1.0
    # shading + small border
    pPr = p._p.get_or_add_pPr()
    shd = OxmlElement('w:shd'); shd.set(qn('w:val'), 'clear'); shd.set(qn('w:color'), 'auto'); shd.set(qn('w:fill'), 'F2F7F8'); pPr.append(shd)
    lines = text.rstrip('\n').split('\n')
    for i, line in enumerate(lines):
        if i: p.add_run().add_break()
        r = p.add_run(line if line else ' ')
        set_run_font(r, cn='宋体', latin='Consolas', size=8.6, color=RGBColor(0x1C, 0x3D, 0x4D))
    return p


def add_picture_caption(doc, caption):
    p = doc.add_paragraph(style='FigureCaption')
    p.add_run(caption)
    return p


def add_portrait_figure(doc, image_path, caption, width_cm=14.2, before=3, after=7):
    p = doc.add_paragraph(style='Normal')
    clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.CENTER, before=before, after=0, keep_next=True)
    p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
    r = p.add_run(); r.add_picture(str(image_path), width=Cm(width_cm))
    add_picture_caption(doc, caption)
    # add a tiny spacer with after spacing (caption already after 8)
    return p


def add_landscape_page_figures(doc, figures, before_after_return=True):
    """Create a landscape section, add [(image_path, caption, width_cm)...], return portrait section.
    Text after this call continues in a fresh portrait section.
    """
    sec = doc.add_section(WD_SECTION_START.NEW_PAGE)
    setup_section(sec, landscape=True); clear_page_number_start(sec); setup_footer(sec, True)
    for i, (path, caption, width_cm) in enumerate(figures):
        p = doc.add_paragraph(style='Normal')
        clean_para(p, first_indent=False, line=None, align=WD_ALIGN_PARAGRAPH.CENTER, before=(0 if i == 0 else 4), after=0, keep_next=True)
        p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
        r = p.add_run(); r.add_picture(str(path), width=Cm(width_cm))
        add_picture_caption(doc, caption)
    if before_after_return:
        sec2 = doc.add_section(WD_SECTION_START.NEW_PAGE)
        setup_section(sec2, landscape=False); clear_page_number_start(sec2); setup_footer(sec2, True)
        return sec2
    return sec


def shade_cell(cell, fill):
    tcPr = cell._tc.get_or_add_tcPr()
    for old in tcPr.findall(qn('w:shd')):
        tcPr.remove(old)
    shd = OxmlElement('w:shd'); shd.set(qn('w:val'), 'clear'); shd.set(qn('w:color'), 'auto'); shd.set(qn('w:fill'), fill)
    after = {qn('w:noWrap'), qn('w:tcMar'), qn('w:textDirection'), qn('w:tcFitText'), qn('w:vAlign'), qn('w:hideMark')}
    for child in list(tcPr):
        if child.tag in after:
            child.addprevious(shd); break
    else:
        tcPr.append(shd)


def set_cell_margins(cell, top=40, start=70, bottom=40, end=70):
    tcPr = cell._tc.get_or_add_tcPr()
    for old in tcPr.findall(qn('w:tcMar')):
        tcPr.remove(old)
    mar = OxmlElement('w:tcMar')
    for tag, val in [('top', top), ('start', start), ('bottom', bottom), ('end', end)]:
        e = OxmlElement('w:' + tag); e.set(qn('w:w'), str(val)); e.set(qn('w:type'), 'dxa'); mar.append(e)
    for child in list(tcPr):
        if child.tag in (qn('w:textDirection'), qn('w:tcFitText'), qn('w:vAlign'), qn('w:hideMark')):
            child.addprevious(mar); break
    else:
        tcPr.append(mar)


def set_table_borders(table, color='A9C0CC', size=4):
    tblPr = table._tbl.tblPr
    for old in tblPr.findall(qn('w:tblBorders')):
        tblPr.remove(old)
    borders = OxmlElement('w:tblBorders')
    for edge in ('top', 'left', 'bottom', 'right', 'insideH', 'insideV'):
        el = OxmlElement('w:' + edge)
        el.set(qn('w:val'), 'single'); el.set(qn('w:sz'), str(size)); el.set(qn('w:space'), '0'); el.set(qn('w:color'), color)
        borders.append(el)
    for child in list(tblPr):
        if child.tag in (qn('w:shd'), qn('w:tblLayout'), qn('w:tblCellMar'), qn('w:tblLook'), qn('w:tblCaption'), qn('w:tblDescription')):
            child.addprevious(borders); break
    else:
        tblPr.append(borders)


def mark_header_row(row):
    trPr = row._tr.get_or_add_trPr()
    h = OxmlElement('w:tblHeader'); h.set(qn('w:val'), 'true'); trPr.append(h)


def no_split(row):
    trPr = row._tr.get_or_add_trPr()
    e = OxmlElement('w:cantSplit'); e.set(qn('w:val'), 'true'); trPr.append(e)


def add_table_caption(doc, text):
    p = doc.add_paragraph(style='TableCaption')
    p.add_run(text)
    return p


def add_table(doc, caption, headers, rows, widths_cm, aligns=None, font_size=10.0, header_fill='E6F4F0', note=None, header_size=None):
    if caption:
        add_table_caption(doc, caption)
    table = doc.add_table(rows=1 + len(rows), cols=len(headers))
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    table.autofit = False
    set_table_borders(table)
    if aligns is None:
        aligns = ['left'] * len(headers)
    align_map = {'left': WD_ALIGN_PARAGRAPH.LEFT, 'center': WD_ALIGN_PARAGRAPH.CENTER, 'right': WD_ALIGN_PARAGRAPH.RIGHT}
    for ri, row in enumerate(table.rows):
        no_split(row)
        for ci, cell in enumerate(row.cells):
            cell.width = Cm(widths_cm[ci]); cell.vertical_alignment = WD_ALIGN_VERTICAL.CENTER
            set_cell_margins(cell)
            text = headers[ci] if ri == 0 else rows[ri - 1][ci]
            # set cell text; allow line breaks
            parts = str(text).split('\n')
            for pi, part in enumerate(parts):
                p = cell.paragraphs[0] if pi == 0 else cell.add_paragraph()
                clean_para(p, first_indent=False, line=None, align=(WD_ALIGN_PARAGRAPH.CENTER if ri == 0 else align_map[aligns[ci]]), before=0, after=0)
                p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
                add_runs(p, part, size=(header_size or font_size) if ri == 0 else font_size, bold_default=(ri == 0))
            if ri == 0:
                shade_cell(cell, header_fill)
            elif ri % 2 == 0:
                shade_cell(cell, 'F8FBFC')
    mark_header_row(table.rows[0])
    # set column widths too
    for ci, w in enumerate(widths_cm):
        table.columns[ci].width = Cm(w)
    if note:
        p = doc.add_paragraph(style='TableNote'); p.add_run(note)
    else:
        # small spacer paragraph after table
        p = doc.add_paragraph(style='Normal'); clean_para(p, first_indent=False, line=None, before=0, after=0); p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE; p.paragraph_format.line_spacing = 1.0
    return table


def configure_styles(doc):
    normal = doc.styles['Normal']
    normal.font.name = 'Times New Roman'; normal.font.size = Pt(12)
    rPr = normal.element.get_or_add_rPr(); rFonts = rPr.find(qn('w:rFonts'))
    if rFonts is None:
        rFonts = OxmlElement('w:rFonts'); rPr.insert(0, rFonts)
    rFonts.set(qn('w:ascii'), 'Times New Roman'); rFonts.set(qn('w:hAnsi'), 'Times New Roman'); rFonts.set(qn('w:eastAsia'), '宋体')
    pf = normal.paragraph_format
    pf.line_spacing_rule = WD_LINE_SPACING.EXACTLY; pf.line_spacing = Pt(20)
    pf.first_line_indent = Pt(24); pf.alignment = WD_ALIGN_PARAGRAPH.JUSTIFY
    pf.space_before = Pt(0); pf.space_after = Pt(0)

    for name, size, align, before, after, bold in [
        ('Heading 1', 15, WD_ALIGN_PARAGRAPH.CENTER, 10, 12, True),
        ('Heading 2', 12, WD_ALIGN_PARAGRAPH.LEFT, 12, 4, True),
        ('Heading 3', 12, WD_ALIGN_PARAGRAPH.LEFT, 8, 2, True),
    ]:
        st = doc.styles[name]
        st.font.name = 'Times New Roman'; st.font.size = Pt(size); st.font.bold = bold; st.font.color.rgb = BLACK
        rPr = st.element.get_or_add_rPr(); rFonts = rPr.find(qn('w:rFonts'))
        if rFonts is None:
            rFonts = OxmlElement('w:rFonts'); rPr.insert(0, rFonts)
        rFonts.set(qn('w:ascii'), 'Times New Roman'); rFonts.set(qn('w:hAnsi'), 'Times New Roman'); rFonts.set(qn('w:eastAsia'), '宋体')
        pf = st.paragraph_format; pf.first_line_indent = Pt(0); pf.alignment = align
        pf.space_before = Pt(before); pf.space_after = Pt(after)
        pf.line_spacing_rule = WD_LINE_SPACING.SINGLE; pf.keep_with_next = True
        pf.page_break_before = False

    def add_custom(name, size, bold=False, italic=False, color=None, align=WD_ALIGN_PARAGRAPH.CENTER, before=0, after=0):
        st = doc.styles.add_style(name, 1)
        st.base_style = normal
        st.font.name = 'Times New Roman'; st.font.size = Pt(size); st.font.bold = bold; st.font.italic = italic
        if color is not None: st.font.color.rgb = color
        rPr = st.element.get_or_add_rPr(); rFonts = rPr.find(qn('w:rFonts'))
        if rFonts is None:
            rFonts = OxmlElement('w:rFonts'); rPr.insert(0, rFonts)
        rFonts.set(qn('w:ascii'), 'Times New Roman'); rFonts.set(qn('w:hAnsi'), 'Times New Roman'); rFonts.set(qn('w:eastAsia'), '宋体')
        pf = st.paragraph_format; pf.first_line_indent = Pt(0); pf.alignment = align; pf.space_before = Pt(before); pf.space_after = Pt(after); pf.line_spacing_rule = WD_LINE_SPACING.SINGLE; pf.line_spacing = 1.0
        return st
    add_custom('FigureCaption', 10.5, bold=False, align=WD_ALIGN_PARAGRAPH.CENTER, before=2, after=8)
    add_custom('TableCaption', 10.5, bold=True, align=WD_ALIGN_PARAGRAPH.CENTER, before=7, after=3)
    add_custom('TableNote', 9.0, bold=False, color=GRAY, align=WD_ALIGN_PARAGRAPH.LEFT, before=2, after=7)
    add_custom('CoverText', 12, align=WD_ALIGN_PARAGRAPH.CENTER)
    return doc
