"""Strict check of a .xlsx the program wrote: the parts must be a readable zip,
every XML part must parse with a real XML parser, the worksheet elements must
follow the order CT_Worksheet fixes, and the text in the cells must be the text
that went in (no lost or broken characters). Excel refuses the whole file with a
«repair» prompt when any of this is wrong, while LibreOffice often opens it
anyway, so this runs in CI on every build.

usage: python tools/check_xlsx.py file.xlsx [file.xlsx ...]
"""
import sys
import zipfile
import xml.etree.ElementTree as ET

NS = '{http://schemas.openxmlformats.org/spreadsheetml/2006/main}'

# the child order of <worksheet> in the OOXML schema (CT_Worksheet)
ORDER = ['sheetPr', 'dimension', 'sheetViews', 'sheetFormatPr', 'cols', 'sheetData',
         'sheetCalcPr', 'sheetProtection', 'protectedRanges', 'scenarios', 'autoFilter',
         'sortState', 'dataConsolidate', 'customSheetViews', 'mergeCells', 'phoneticPr',
         'conditionalFormatting', 'dataValidations', 'hyperlinks', 'printOptions',
         'pageMargins', 'pageSetup', 'headerFooter', 'rowBreaks', 'colBreaks',
         'customProperties', 'cellWatches', 'ignoredErrors', 'smartTags', 'drawing',
         'legacyDrawing', 'legacyDrawingHF', 'drawingHF', 'picture', 'oleObjects',
         'controls', 'webPublishItems', 'tableParts', 'extLst']

problems = []


def fail(path, msg):
    problems.append('%s: %s' % (path, msg))


def check(path):
    try:
        z = zipfile.ZipFile(path)
    except Exception as e:
        fail(path, 'not a zip: %s' % e)
        return
    bad = z.testzip()
    if bad:
        fail(path, 'corrupt zip entry %s' % bad)

    names = z.namelist()
    for need in ('[Content_Types].xml', '_rels/.rels', 'xl/workbook.xml',
                 'xl/_rels/workbook.xml.rels', 'xl/styles.xml', 'xl/worksheets/sheet1.xml'):
        if need not in names:
            fail(path, 'missing part %s' % need)

    for name in names:
        if not (name.endswith('.xml') or name.endswith('.rels')):
            continue
        data = z.read(name)
        try:
            # bytes in: the parser insists on valid UTF-8 and on well-formed markup,
            # so an unescaped & or a stray control character fails here
            ET.fromstring(data)
        except Exception as e:
            fail(path, '%s does not parse: %s' % (name, e))

    if 'xl/worksheets/sheet1.xml' not in names:
        return
    root = ET.fromstring(z.read('xl/worksheets/sheet1.xml'))
    tags = [c.tag.replace(NS, '') for c in root]
    known = [ORDER.index(t) for t in tags if t in ORDER]
    if known != sorted(known):
        fail(path, 'worksheet elements are out of schema order: %s' % tags)

    texts = [t.text or '' for t in root.iter(NS + 't')]
    joined = ''.join(texts)
    for ch in joined:
        if ord(ch) < 0x20 and ch not in '\t\n\r':
            fail(path, 'control character U+%04X reached the sheet' % ord(ch))
        if ord(ch) in (0xFFFE, 0xFFFF):
            fail(path, 'character U+%04X is not allowed in XML' % ord(ch))

    # the escape test writes text full of XML trouble; it must come back whole
    if 'escape' in path.lower():
        for needle in ('S&T', '<PM-2026/12>', '"خطة الصيانة"', "'علامة اقتباس'",
                       '21/24', '\\', '\n', 'السطر الثاني'):
            if needle not in joined:
                fail(path, 'text %r did not survive the round trip' % needle)
        if 'S&amp;T' in joined:
            fail(path, 'the escaping leaked into the cell text (double escaping)')

    # an independent reader: openpyxl opens the workbook and reads every cell
    try:
        import openpyxl
    except ImportError:
        print('  (openpyxl not installed, skipped the independent read)')
    else:
        try:
            wb = openpyxl.load_workbook(path)
            ws = wb.worksheets[0]
            rows = list(ws.iter_rows(values_only=True))
            print('  openpyxl read %d rows, first: %r' % (len(rows), rows[0][0] if rows else None))
        except Exception as e:
            fail(path, 'openpyxl cannot open it: %s' % e)

    print('  %d parts, %d text cells' % (len(names), len(texts)))


for p in sys.argv[1:]:
    print('checking', p)
    check(p)

if problems:
    print('FAILED')
    for p in problems:
        print('  -', p)
    sys.exit(1)
print('all xlsx checks passed')
