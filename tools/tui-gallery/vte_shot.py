# ansi 글 (터미널로 간 바이트 그대로) → PNG: gnome-terminal 과 같은 VTE 가 그린다. 화면에 창을 띄우지 않는다 (broadway, 127.0.0.1)
#   vte_shot.py IN.ansi OUT.png COLSxROWS [FONT]
import os, subprocess, sys, time
port = '9949'
srv = subprocess.Popen(['broadwayd', '--port', port, '--address', '127.0.0.1', ':9'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(0.5)
os.environ.pop('DISPLAY', None); os.environ.pop('WAYLAND_DISPLAY', None)
os.environ.update(GDK_BACKEND='broadway', BROADWAY_DISPLAY=':9')
import gi
gi.require_version('Gtk', '3.0'); gi.require_version('Vte', '2.91')
from gi.repository import Gtk, Vte, GLib, Pango, Gdk
src, out, size = sys.argv[1:4]
font = sys.argv[4] if len(sys.argv) > 4 else 'Ubuntu Sans Mono 13'
cols, rows = map(int, size.split('x'))
try:
    win = Gtk.OffscreenWindow(); term = Vte.Terminal()
    term.set_font(Pango.FontDescription(font)); term.set_size(cols, rows); term.set_scrollback_lines(0)
    term.set_cursor_blink_mode(Vte.CursorBlinkMode.OFF)
    rgba = lambda s: (lambda c: (c.parse(s), c)[1])(Gdk.RGBA())
    # Ubuntu 의 gnome-terminal 기본: 테마 색 (Yaru: 흰 글 · #300A24) + GNOME 팔레트
    pal = ['#171421','#C01C28','#26A269','#A2734C','#12488B','#A347BA','#2AA1B3','#D0CFCC','#5E5C64','#F66151','#33DA7A','#E9AD0C','#2A7BDE','#C061CB','#33C7DE','#FFFFFF']
    term.set_colors(rgba('#FFFFFF'), rgba('#300A24'), [rgba(p) for p in pal])
    term.set_size_request(term.get_char_width() * cols + 2, term.get_char_height() * rows + 2); win.add(term); win.show_all(); term.set_size(cols, rows)
    term.feed(open(src, 'rb').read() + b'\x1b[?25l')
    def shot():
        win.get_pixbuf().savev(out, 'png', [], []); print(out, term.get_char_width(), term.get_char_height()); Gtk.main_quit()
    GLib.timeout_add(700, shot); Gtk.main()
finally:
    srv.terminate()
