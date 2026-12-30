import pathlib
ui=pathlib.Path('source/ui.c').read_text()
def has(s): assert s in ui, s
# tokens
for s in ['TOK_DIM_UNFOCUSED','TOK_VEIL_BASE','TOK_FOCUS_LIFT','TOK_TITLE_SCALE']:
    has(s)
# unfocused tiles dimmed, focused lift, lighter veil
has('dim_unfocused')
assert 'veil=118u' not in ui
has('meta_chip')
print('estetica90 ok')
