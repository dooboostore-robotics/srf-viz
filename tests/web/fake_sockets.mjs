// The WebSocket of the page, made up here (open(…, { before: FAKE_SOCKETS })): the page opens three, one connection is the three of one page together.
// In the page: sockets (the connections, last() is the newest) with sent, open(), say(message), close(), and lines.topic · service · action
export const FAKE_SOCKETS = `
  globalThis.sockets = [];
  globalThis.last = () => sockets.at(-1);
  globalThis.WebSocket = class {
    static CONNECTING = 0; static OPEN = 1; static CLOSED = 3;
    static Connection = class {
      lines = {}; sent = []; askedBy = {};
      constructor(page) { this.page = page; }
      open() { for (const line of ['service', 'action', 'topic']) this.lines[line].open(); }
      /** an answer comes where it was asked, the rest with the topics */
      say(message) {
        const data = typeof message === 'string' || message instanceof ArrayBuffer ? message : JSON.stringify(message);
        this.lines[this.askedBy[message.id] ?? 'topic'].onmessage({ data });
      }
      close(line = 'topic') { (this.lines[line] ?? this.lines.service).close(); }
    };
    readyState = 0; bufferedAmount = 0; sent = [];
    constructor(url) {
      this.url = url;
      [, this.line, this.page] = /^ws:.*\\/ws\\/(topic|service|action)\\?page=([0-9a-f]{32})$/.exec(url);
      if (last()?.page !== this.page) sockets.push(new WebSocket.Connection(this.page));
      last().lines[this.line] = this;
      this.connection = last();
    }
    send(data) {
      if (this.readyState !== 1) throw new Error('not open');
      this.sent.push(data); this.connection.sent.push(data);
      if (typeof data === 'string') this.connection.askedBy[JSON.parse(data).id] = this.line;
    }
    open() { this.readyState = 1; this.onopen?.({}); }
    close() { if (this.readyState === 3) return; this.readyState = 3; this.onclose?.({}); }
  };`;
