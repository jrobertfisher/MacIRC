#!/usr/bin/env python3
"""Generates the Settings window's dialog items (prefs_ui.r) and their item
numbers (prefs_ui.h) from one description, so the two can't drift apart.

Run from the source folder: python3 tools/make_prefs_ui.py
"""

W, H = 500, 404          # the Settings window
TOP = 40                 # where a tab's items start

TABS = ['Servers', 'User', 'Interface', 'Sounds', 'DCC', 'CTCP', 'Keys', 'Lists']

SOUND_EVENTS = ['Private message', 'Your nick mentioned', 'Someone joins',
                'Someone leaves', 'Someone is kicked', 'Mode change',
                'Invitation', 'CTCP ping']

# (name, tab or None for every tab, kind, rect (t, l, b, r), text)
items = [
    ('SAVE', None, 'Button', (H - 30, W - 88, H - 10, W - 16), 'Save'),
    ('CANCEL', None, 'Button', (H - 30, W - 176, H - 10, W - 104), 'Cancel'),
    ('TABS', None, 'UserItem', (8, 8, 32, W - 8), ''),
]


def add(name, tab, kind, rect, text=''):
    items.append((name, tab, kind, rect, text))


def field(name, tab, y, label, lw=150, right=W - 24):
    add(name + '_LABEL', tab, 'StaticText', (y, 24, y + 16, 24 + lw), label)
    add(name, tab, 'EditText', (y, 30 + lw, y + 16, right))


def heading(name, tab, y, text):
    add(name, tab, 'StaticText', (y, 20, y + 16, W - 24), text)


# --- Servers
t = 'Servers'
add('SRV_LIST', t, 'UserItem', (TOP + 8, 20, TOP + 136, 360))
for i, (n, label) in enumerate((('SRV_ADD', 'Add...'), ('SRV_EDIT', 'Edit...'),
                                ('SRV_DELETE', 'Delete'),
                                ('SRV_DEFAULT', 'Make Default'))):
    add(n, t, 'Button', (TOP + 8 + i * 28, 374, TOP + 28 + i * 28, W - 24), label)
add('SRV_NOTE', t, 'StaticText', (TOP + 142, 20, TOP + 158, W - 24),
    'The default server (marked with a dot) is used at launch.')
add('AUTOCONNECT', t, 'CheckBox', (TOP + 164, 20, TOP + 182, W - 24),
    'Connect to the default server at launch')
add('RECONNECT', t, 'CheckBox', (TOP + 182, 20, TOP + 200, W - 24),
    'Reconnect if the connection drops')
heading('MODES_HEAD', t, TOP + 210, 'When connected, set my modes:')
add('MODE_I', t, 'CheckBox', (TOP + 230, 32, TOP + 248, W - 24),
    'Invisible (+i): not listed to people outside my channels')
add('MODE_W', t, 'CheckBox', (TOP + 248, 32, TOP + 266, W - 24),
    'Receive WALLOPS (+w): messages to all operators')
add('MODE_S', t, 'CheckBox', (TOP + 266, 32, TOP + 284, W - 24),
    'Receive server notices (+s)')
add('USE_KEYCHAIN', t, 'CheckBox', (TOP + 298, 20, TOP + 316, W - 24),
    'Keep saved passwords in the Keychain')

# --- User (fields 26 apart, so their frames don't touch; notes 6 below)
t = 'User'
heading('ID_HEAD', t, TOP + 6, 'Identity')
field('NICK', t, TOP + 28, 'Nickname:')
field('ALTNICK', t, TOP + 54, 'Alternate nickname:')
field('IDENT', t, TOP + 80, 'Username:')
field('REALNAME', t, TOP + 106, 'Real name:')
add('AUTOEXEC_LABEL', t, 'StaticText', (TOP + 130, 24, TOP + 146, W - 24),
    'Commands to run after connecting:')
add('AUTOEXEC', t, 'EditText', (TOP + 150, 40, TOP + 166, W - 24))
add('AUTOEXEC_NOTE', t, 'StaticText', (TOP + 172, 40, TOP + 188, W - 24),
    'Separate with ;   e.g. /join #mac; /away Busy')
heading('MSG_HEAD', t, TOP + 196, 'Messages')
field('QUIT_MSG', t, TOP + 218, 'Quit message:')
field('AWAY_MSG', t, TOP + 244, 'Away message:')
field('FINGER', t, TOP + 270, 'Finger reply:')
add('MSG_NOTE', t, 'StaticText', (TOP + 292, 180, TOP + 308, W - 24),
    'Blank quit message: "Mac#IRC 1.0.1 on a" Mac')

# --- Interface
t = 'Interface'
heading('WIN_HEAD', t, TOP + 6, 'Windows')
add('USE_TABS', t, 'CheckBox', (TOP + 26, 32, TOP + 44, 250), 'Open channels in tabs')
add('SHOW_USERS', t, 'CheckBox', (TOP + 44, 32, TOP + 62, 250), 'Show the Users window')
add('TIMESTAMPS', t, 'CheckBox', (TOP + 62, 32, TOP + 80, 250), 'Show timestamps')
heading('TEXT_HEAD', t, TOP + 90, 'Text')
add('FONT_LABEL', t, 'StaticText', (TOP + 112, 32, TOP + 128, 72), 'Font:')
add('FONT', t, 'UserItem', (TOP + 110, 76, TOP + 130, 250))
add('SIZE_LABEL', t, 'StaticText', (TOP + 112, 270, TOP + 128, 304), 'Size:')
add('SIZE', t, 'UserItem', (TOP + 110, 308, TOP + 130, 370))
heading('COL_HEAD', t, TOP + 142, 'Colors (click a color to change it)')
for i, (n, label) in enumerate((('COL_OWN', 'My messages'),
                                ('COL_OTHER', "Others' messages"),
                                ('COL_PRIV', 'Private messages'),
                                ('COL_EVENT', 'Joins, parts and events'))):
    col, row = i % 2, i // 2
    x, y = 32 + col * 230, TOP + 164 + row * 26
    add(n, t, 'UserItem', (y, x, y + 18, x + 30))
    add(n + '_LABEL', t, 'StaticText', (y + 1, x + 38, y + 17, x + 220), label)
add('MIRC_COLORS', t, 'CheckBox', (TOP + 222, 32, TOP + 240, W - 24),
    'Show mIRC colors and formatting')
add('NICK_COLORS', t, 'CheckBox', (TOP + 240, 32, TOP + 258, W - 24),
    'Give each nick its own color')
heading('QUIT_HEAD', t, TOP + 268, 'Quitting')
add('ASK_QUIT', t, 'CheckBox', (TOP + 290, 32, TOP + 308, W - 24),
    'Ask for a farewell message when I quit')

# --- Sounds
t = 'Sounds'
add('SOUNDS', t, 'CheckBox', (TOP + 8, 20, TOP + 26, W - 24), 'Play sounds')
add('SND_NOTE', t, 'StaticText', (TOP + 28, 38, TOP + 44, W - 24),
    'Choosing a sound plays it. Your own sounds can go in the "Sounds" folder next to Mac#IRC.')
for i, ev in enumerate(SOUND_EVENTS):
    y = TOP + 52 + i * 26
    add('SND_ON_%d' % i, t, 'CheckBox', (y + 1, 32, y + 19, 210), ev)
    add('SND_POP_%d' % i, t, 'UserItem', (y, 216, y + 20, 420))

# --- DCC
t = 'DCC'
add('DCC_PASSIVE', t, 'CheckBox', (TOP + 8, 20, TOP + 26, W - 24),
    'Passive DCC (recommended)')
add('DCC_PASSIVE_NOTE', t, 'StaticText', (TOP + 28, 38, TOP + 76, W - 24),
    'Behind a home router, people can\'t connect to your Mac. With passive '
    'DCC, your Mac connects to them instead. Turn off only if your router '
    'forwards a port to this Mac.')
add('DCC_AUTO', t, 'CheckBox', (TOP + 84, 20, TOP + 102, W - 24),
    'Accept files without asking')
add('DCC_FOLDER_NOTE', t, 'StaticText', (TOP + 108, 38, TOP + 140, W - 24),
    'Files are saved in the "Downloads" folder, next to Mac#IRC. '
    'MacBinary files are unpacked.')

# --- CTCP
t = 'CTCP'
heading('CTCP_HEAD', t, TOP + 6, 'Answer these requests from other people:')
for i, (n, label) in enumerate((
        ('CTCP_VERSION', 'VERSION: which IRC program and Mac I use'),
        ('CTCP_PING', 'PING: lets people time the connection to me'),
        ('CTCP_TIME', 'TIME: my Mac\'s date and time'),
        ('CTCP_FINGER', 'FINGER: the finger reply on the User tab'),
        ('CTCP_CLIENTINFO', 'CLIENTINFO: which requests I answer'))):
    add(n, t, 'CheckBox', (TOP + 26 + i * 18, 32, TOP + 44 + i * 18, W - 24), label)
field('VERSION_REPLY', t, TOP + 128, 'Version reply:')
add('VERSION_NOTE', t, 'StaticText', (TOP + 150, 180, TOP + 166, W - 24),
    'Blank: "Mac#IRC 1.0.1 on a" Mac')
add('CTCP_FLOOD', t, 'CheckBox', (TOP + 178, 20, TOP + 196, W - 24),
    'Ignore floods (more than 4 requests in 10 seconds)')

# --- Keys (F1-F12)
t = 'Keys'
heading('KEYS_HEAD', t, TOP + 6, 'Function keys: text to send, or commands')
for i in range(12):
    col, row = i // 6, i % 6
    x, y = 24 + col * 230, TOP + 28 + row * 26
    add('FKEY_%d_LABEL' % i, t, 'StaticText', (y, x, y + 16, x + 30), 'F%d:' % (i + 1))
    add('FKEY_%d' % i, t, 'EditText', (y, x + 36, y + 16, x + 216))
add('KEYS_NOTE', t, 'StaticText', (TOP + 192, 24, TOP + 256, W - 24),
    'Separate commands with ;   $nick is the person selected in the Users '
    'window, $chan the front channel.   e.g. /whois $nick\r'
    'No function keys?  \x111 to \x119 are F1 to F9, and \x110 is F10.')

# --- Lists
t = 'Lists'
heading('IGNORE_HEAD', t, TOP + 6,
        'Ignore these people (a nick, or nick!user@host with * for any part):')
add('IGNORE', t, 'EditText', (TOP + 26, 26, TOP + 58, W - 26))
heading('HIGHLIGHT_HEAD', t, TOP + 72, 'Highlight messages with these words '
        '(besides my nick):')
add('HIGHLIGHT', t, 'EditText', (TOP + 92, 26, TOP + 124, W - 26))
heading('NOTIFY_HEAD', t, TOP + 138, 'Tell me when these people are on IRC:')
add('NOTIFY', t, 'EditText', (TOP + 158, 26, TOP + 190, W - 26))
add('LISTS_NOTE', t, 'StaticText', (TOP + 204, 24, TOP + 252, W - 24),
    'Separate them with spaces. /ignore, /unignore, /notify and /unnotify '
    'change these lists from the Input Line too.')

# the panel's frame: last, so clicks find the items drawn on it first
add('PANEL', None, 'UserItemOff', (31, 8, H - 40, W - 8))

# --- the server editor (DLOG 141)
SW, SH = 380, 352
server_items = [
    ('OK', 'Button', (SH - 30, SW - 88, SH - 10, SW - 16), 'OK'),
    ('CANCEL', 'Button', (SH - 30, SW - 176, SH - 10, SW - 104), 'Cancel'),
]


def sfield(name, y, label, right=SW - 16):
    server_items.append((name + '_LABEL', 'StaticText', (y, 16, y + 16, 130), label))
    server_items.append((name, 'EditText', (y, 136, y + 16, right), ''))


sfield('NAME', 14, 'Name:')
sfield('HOST', 38, 'Server address:')
sfield('PORT', 62, 'Port:', right=200)
server_items.append(('TLS', 'CheckBox', (60, 214, 78, SW - 16), 'Secure (TLS)'))
sfield('PASSWORD', 88, 'Server password:')
sfield('CHANNELS', 112, 'Join channels:')
server_items.append(('CHAN_NOTE', 'StaticText', (134, 136, 150, SW - 16),
                     'e.g. #mac,#retro'))
server_items.append(('HIDE_MOTD', 'CheckBox', (156, 16, 174, SW - 16),
                     'Hide the message of the day'))
server_items.append(('TLS_NOTE', 'StaticText', (180, 16, 212, SW - 16),
                     'Secure connections usually use port 6697; plain ones 6667.'))
server_items.append(('SASL_HEAD', 'StaticText', (220, 16, 236, SW - 16),
                     'Account login (SASL), for a registered nick:'))
sfield('ACCOUNT', 242, 'Account:')
sfield('ACCOUNT_PW', 266, 'Password:')
server_items.append(('SASL_NOTE', 'StaticText', (290, 136, 306, SW - 16),
                     'Also your nick on this server'))

# --- File > Connect (DLOG 142)
CW, CH = 360, 120
connect_items = [
    ('OK', 'Button', (CH - 30, CW - 88, CH - 10, CW - 16), 'Connect'),
    ('CANCEL', 'Button', (CH - 30, CW - 176, CH - 10, CW - 104), 'Cancel'),
    ('LABEL', 'StaticText', (18, 16, 34, 90), 'Server:'),
    ('SERVER', 'UserItem', (16, 92, 36, CW - 16), ''),
    ('EDIT', 'Button', (52, 92, 72, 220), 'Edit Servers...'),
]


def rez_items(lst, with_tab=True):
    out = []
    for it in lst:
        if with_tab:
            name, tab, kind, r, text = it
        else:
            name, kind, r, text = it
        rect = '{ %d, %d, %d, %d }' % r
        if kind == 'UserItem':
            body = 'UserItem { enabled }'
        elif kind == 'UserItemOff':
            body = 'UserItem { disabled }'
        elif kind == 'StaticText':
            body = 'StaticText { disabled, "%s" }' % text
        elif kind == 'EditText':
            body = 'EditText { enabled, "" }'
        else:
            body = '%s { enabled, "%s" }' % (kind, text)
        out.append('    %s, %s' % (rect, body))
    return ';\n'.join(out)


def esc(s):
    """a Rez string: quotes escaped, control characters (the command key's
    symbol, line breaks) as \\0xNN"""
    s = s.replace('\\', '\\\\').replace('"', '\\"')
    return ''.join('\\0x%02X' % ord(c) if ord(c) < 32 else c for c in s)


for lst in (items,):
    pass
items = [(n, t, k, r, esc(x)) for n, t, k, r, x in items]
server_items = [(n, k, r, esc(x)) for n, k, r, x in server_items]
connect_items = [(n, k, r, esc(x)) for n, k, r, x in connect_items]

r = ['/* generated by tools/make_prefs_ui.py; do not edit */',
     'resource \'DLOG\' (140, "PREFS_DLOG") {',
     '    { 40, 40, %d, %d }, movableDBoxProc, invisible, noGoAway, 0, 140,' % (40 + H, 40 + W),
     '    "Settings", alertPositionMainScreen', '};',
     'resource \'DITL\' (140, "PREFS_DITL") { {', rez_items(items), '} };', '',
     'resource \'DLOG\' (141, "SERVER_DLOG") {',
     '    { 60, 60, %d, %d }, movableDBoxProc, invisible, noGoAway, 0, 141,' % (60 + SH, 60 + SW),
     '    "Server", alertPositionMainScreen', '};',
     'resource \'DITL\' (141, "SERVER_DITL") { {', rez_items(server_items, False), '} };', '',
     'resource \'DLOG\' (142, "CONNECT2_DLOG") {',
     '    { 80, 80, %d, %d }, movableDBoxProc, invisible, noGoAway, 0, 142,' % (80 + CH, 80 + CW),
     '    "Connect", alertPositionMainScreen', '};',
     'resource \'DITL\' (142, "CONNECT2_DITL") { {', rez_items(connect_items, False), '} };', '']
open('prefs_ui.r', 'w', encoding='mac_roman').write('\n'.join(r))

h = ['/* generated by tools/make_prefs_ui.py; do not edit */',
     '#ifndef MACIRC_PREFS_UI_H', '#define MACIRC_PREFS_UI_H', '',
     '#define PREFS_DLOG_ID\t140', '#define SERVER_DLOG_ID\t141',
     '#define CONNECT2_DLOG_ID\t142', '',
     '#define PREFS_NTABS\t%d' % len(TABS),
     '#define PREFS_NSOUNDS\t%d' % len(SOUND_EVENTS), '']
h.append('enum { ' + ', '.join('TAB_%s' % x.upper() for x in TABS) + ' };')
h.append('static const char *prefs_tab_names[PREFS_NTABS] = { ' +
         ', '.join('"%s"' % x for x in TABS) + ' };')
h.append('static const char *prefs_sound_events[PREFS_NSOUNDS] = { ' +
         ', '.join('"%s"' % x for x in SOUND_EVENTS) + ' };')
h.append('')
for i, (n, t, k, rr, x) in enumerate(items, 1):
    h.append('#define PI_%s\t%d' % (n, i))
h.append('#define PI_COUNT\t%d' % len(items))
h.append('/* each item\'s tab, or -1 for every tab */')
h.append('static const signed char prefs_item_tab[PI_COUNT + 1] = { -1, ' +
         ', '.join(str(TABS.index(t)) if t else '-1' for n, t, k, rr, x in items) + ' };')
h.append('')
for i, (n, k, rr, x) in enumerate(server_items, 1):
    h.append('#define SI_%s\t%d' % (n, i))
h.append('')
for i, (n, k, rr, x) in enumerate(connect_items, 1):
    h.append('#define CI_%s\t%d' % (n, i))
h += ['', '#endif', '']
open('prefs_ui.h', 'w').write('\n'.join(h))
print('items', len(items), 'server', len(server_items), 'connect', len(connect_items))
