// <srf-app-servers>: in the target picker, the servers (Apps) this viewer connects to: add one, take it away, connect, disconnect.
// Below them the Apps that are reached but did not come here themselves: ask them to connect to this viewer (rpc app/ask_to_connect).
// It is what PeerNetwork::add_server … do in the gateway (rpc app/add_server …), and with "also next time" also network.servers of the gateway's --config file.
import { createElement, elementDefine, eventClickDelegateLight, onConnectedAfter, onConnectedBody, query, setInterval } from '@dooboostore/simple-web-component';
import { rpc, selfOrigin } from '../utils/gateway.ts';
import { say, t, type Said } from '../utils/i18n.ts';

interface Server { name: string; address: string; connect: boolean; at?: string }
interface Info { servers?: Server[]; links?: { id: string; endpoint: string; dir: 'in' | 'out'; ready?: boolean }[] }
interface Self { port?: number; security?: boolean; public_key?: string; config?: string }
interface Found { name: string; host: string; port: number; auth?: boolean; id?: string }

const SURE_MS = 3000;

export interface AppServers extends HTMLElement {
  /** the Apps of the page: { origin: name#id, name } */
  apps(): { origin: string; name: string }[];
}

export default (w: Window) => {
  const tagName = 'srf-app-servers';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AppServersImpl extends w.HTMLElement implements AppServers {
    apps: AppServers['apps'] = () => [];
    private self: Self = {};
    private info: Info = {};
    private shown = '';
    private busy = '';  // the server that is being changed
    private sure = '';  // "Remove" was pressed once
    @query('.servers') private rows!: HTMLElement;
    @query('.asks') private asks!: HTMLElement;
    @query('.add') private opener!: HTMLElement;
    @query('form') private form!: HTMLFormElement;
    @query('.found') private found!: HTMLElement;
    @query('.said') private said!: HTMLElement;
    @query('.anyway') private anyway!: HTMLElement;
    @query('.go') private go!: HTMLButtonElement;

    @onConnectedBody
    render() {
      return `
        <div class="title">${t('srf-viz.app_servers.servers_this_viz_connects_to')}</div>
        <div class="servers"></div>
        <button type="button" class="add">＋ ${t('srf-viz.app_servers.add_an_app')}</button>
        <form hidden autocomplete="off">
          <div class="found"></div>
          <label><span>${t('srf-viz.app_servers.address')}</span><input name="address" placeholder="192.168.0.20:9000" maxlength="262" required spellcheck="false"></label>
          <label><span>${t('srf-viz.app_servers.name')}</span><input name="name" placeholder="robot1" maxlength="255" spellcheck="false"></label>
          <label class="secure"><span>${t('srf-viz.app_servers.its_public_key')}</span><input name="public_key" placeholder="srf-key:…" spellcheck="false"></label>
          <label class="keep"><input name="keep" type="checkbox" checked><span class="keep-text"></span></label>
          <div class="secure mine"><span>${t('srf-viz.app_servers.give_it_this_key')}</span><code></code><button type="button" class="copy">${t('srf-viz.app_servers.copy')}</button></div>
          <div class="said" role="status"></div>
          <div class="buttons"><button type="submit" class="go">${t('srf-viz.app_servers.connect')}</button><button type="button" class="anyway" hidden>${t('srf-viz.app_servers.add_it_anyway')}</button><button type="button" class="cancel">${t('srf-viz.app_servers.cancel')}</button></div>
        </form>
        <div class="title ask-title">${t('srf-viz.app_servers.ask_an_app_to_connect_here')}</div>
        <div class="asks"></div>
      `;
    }

    @onConnectedAfter
    async start() {
      this.form.addEventListener('submit', (event) => { event.preventDefault(); this.add(true); });
      this.refresh();
      this.self = await rpc('viz/self').catch(() => ({}));
      for (const part of this.querySelectorAll<HTMLElement>('.secure')) part.hidden = !this.self.security;
      this.querySelector<HTMLElement>('.mine')!.hidden = !this.self.public_key;
      this.querySelector('code')!.textContent = this.self.public_key ?? '';
      this.field('public_key').required = !!this.self.security;
      this.field('keep').disabled = !this.self.config;
      this.field('keep').checked = !!this.self.config;
      say(this.querySelector<HTMLElement>('.keep-text')!, this.self.config ? t('srf-viz.app_servers.also_next_time', this.self.config) : t('srf-viz.app_servers.until_this_viz_stops'));
    }

    private field(name: string) { return this.form.elements.namedItem(name) as HTMLInputElement; }

    @setInterval(1000)
    async refresh() {
      const app = selfOrigin();
      if (!app) return;
      const info: Info & { error?: string } = await rpc('app/info', { app }, 3000).catch(() => ({ error: 'silent' }));
      if (info.error) return;
      this.info = info;
      this.showRows();
    }

    /** why nobody can be asked now, else '' */
    private closed(): Said {
      if (!this.self.port) return t('srf-viz.app_servers.this_viz_is_not_open');
      return this.self.security ? '' : t('srf-viz.app_servers.only_with_security');
    }

    private stateOf(server: Server) {
      if (!server.connect) return 'off';
      return this.info.links?.some((link) => link.dir === 'out' && link.ready && link.endpoint === (server.at || server.address)) ? 'on' : 'trying';
    }

    private showRows() {
      const servers = (this.info.servers ?? []).map((server) => ({ ...server, state: this.stateOf(server) }));
      const came = new Set((this.info.links ?? []).filter((link) => link.dir === 'in').map((link) => link.id));
      const others = this.apps().filter(({ origin }) => origin !== selfOrigin() && !came.has(origin.slice(origin.lastIndexOf('#') + 1)));
      const shown = JSON.stringify([others.map(({ origin }) => origin), this.self, servers.map(({ name, address, at, state }) => [name, address, at, state]), this.busy, this.sure]);
      if (shown === this.shown) return;  // the buttons stay under the pointer and keep the focus
      this.shown = shown;
      const button = (text: Said, onclick: () => void, disabled: boolean) => say(createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button' }, property: { onclick, disabled } }), text);
      this.rows.replaceChildren(...servers.map(({ name, address, at, state }) => {
        const row = createElement<HTMLElement>(w, 'div', { attrs: { class: 'server' } });
        const dot = createElement<HTMLElement>(w, 'span', { attrs: { class: `target-dot ${state === 'on' ? 'on' : state}` }, property: { textContent: state === 'on' ? '●' : '○' } });
        const title = createElement<HTMLElement>(w, 'span', { attrs: { class: 'target-name' }, property: { textContent: name, title: name } });
        const where = createElement<HTMLElement>(w, 'span', { attrs: { class: 'where muted' }, property: { textContent: (name === address ? '' : address) + (at && at !== address ? ` → ${at}` : '') } });
        const text = say(createElement<HTMLElement>(w, 'span', { attrs: { class: 'muted' } }), state === 'on' ? t('srf-viz.app_servers.connected') : state === 'trying' ? t('srf-viz.app_servers.connecting') : t('srf-viz.app_servers.disconnected'));
        row.append(dot, title, where, text,
          state === 'off' ? button(t('srf-viz.app_servers.connect'), () => this.change('connect', name), !!this.busy) : button(t('srf-viz.app_servers.disconnect'), () => this.change('disconnect', name), !!this.busy),
          button(this.sure === name ? t('srf-viz.app_servers.really_remove') : t('srf-viz.app_servers.remove'), () => this.askRemove(name), !!this.busy));
        return row;
      }));
      const why = this.closed();
      if (why) say(this.asks, why);
      else if (!others.length) say(this.asks, t('srf-viz.app_servers.nobody_to_ask'));
      else this.asks.replaceChildren(...others.map(({ origin, name }) => {
        const row = createElement<HTMLElement>(w, 'div', { attrs: { class: 'server ask' } });
        row.append(createElement<HTMLElement>(w, 'span', { attrs: { class: 'target-name' }, property: { textContent: origin.slice(0, -10), title: origin } }), button(t('srf-viz.app_servers.connect_to_me'), () => this.ask(origin, name), !!this.busy));
        return row;
      }));
    }

    private sureTimer = 0;
    private askRemove(name: string) {
      w.clearTimeout(this.sureTimer);
      if (this.sure === name) { this.sure = ''; this.change('remove', name); return; }
      this.sure = name;
      this.sureTimer = w.setTimeout(() => { this.sure = ''; this.showRows(); }, SURE_MS);
      this.showRows();
    }

    private async change(what: 'connect' | 'disconnect' | 'remove', name: string) {
      this.busy = name;
      this.showRows();
      try {
        this.tell(await rpc(`app/${what}_server`, { name }));
      } catch (error) {
        this.say(t('srf-viz.app_servers.failed', name, (error as Error).message), true);
      }
      this.busy = '';
      this.shown = '';
      this.refresh();
    }

    private async ask(app: string, name: string) {
      this.busy = app;
      this.showRows();
      this.say(t('srf-viz.app_servers.asking', name));
      try {
        const { address } = await rpc('app/ask_to_connect', { app });
        this.say(t('srf-viz.app_servers.it_came', name, address));
      } catch (error) {
        this.say(t('srf-viz.app_servers.failed', name, (error as Error).message), true);
      }
      this.busy = '';
      this.shown = '';
      this.refresh();
    }

    private say(text: Said, bad = false) {
      this.said.classList.toggle('bad', bad);
      say(this.said, text);
      (this.form.hidden ? this.rows : this.go.parentElement!).before(this.said);  // next to what was pressed
    }
    private tell(answer: { not_kept?: string }) {
      if (answer.not_kept) this.say(t('srf-viz.app_servers.not_written', this.self.config ?? '', answer.not_kept), true);
      else this.say('');
    }

    @eventClickDelegateLight('.add')
    onAdd() {
      this.open(true);
      this.field('address').focus();
      this.look();
    }

    @eventClickDelegateLight('.cancel')
    onCancel() { this.open(false); this.opener.focus(); }

    private open(on: boolean) {
      this.form.hidden = !on;
      this.opener.hidden = on;
      this.anyway.hidden = true;
      this.say('');
    }

    /** Apps that announce themselves on this network and are not connected here yet */
    private async look() {
      say(this.found, t('srf-viz.app_servers.looking'));
      const reply: { apps?: Found[]; self_id?: string } = await rpc('apps/discover', { seconds: 1.5 }, 8000).catch(() => ({}));
      const here = new Set([reply.self_id, ...(this.info.links ?? []).map((link) => link.id)]);
      const others = (reply.apps ?? []).filter((app) => !here.has(app.id));
      if (!others.length) { say(this.found, t('srf-viz.app_servers.none_found')); return; }
      this.found.replaceChildren(...others.map((app) => {
        const pick = createElement<HTMLButtonElement>(w, 'button', { attrs: { type: 'button' }, property: {
          textContent: `${app.name} ${app.host}:${app.port}${app.auth ? ' 🔒' : ''}`,
          onclick: () => { this.field('address').value = `${app.host}:${app.port}`; this.field('name').value = app.name; (this.self.security ? this.field('public_key') : this.go).focus(); },
        } });
        return pick;
      }));
    }

    @eventClickDelegateLight('.anyway')
    onAnyway() { this.add(false); }

    private async add(connect: boolean) {
      if (this.go.disabled) return;
      const text = (name: string) => this.field(name).value.trim();
      this.go.disabled = true;
      this.anyway.hidden = true;
      this.say(t('srf-viz.app_servers.connecting'));
      try {
        const answer = await rpc('app/add_server', { address: text('address'), name: text('name'), public_key: text('public_key'), keep: this.field('keep').checked, connect });
        this.form.reset();
        this.field('keep').checked = !!this.self.config;
        this.open(false);
        this.tell(answer);
      } catch (error) {
        this.say(t('srf-viz.app_servers.failed', text('name') || text('address'), (error as Error).message), true);
        this.anyway.hidden = !connect;  // the App may be switched off now
      }
      this.go.disabled = false;
      this.refresh();
    }

    @eventClickDelegateLight('.copy')
    async onCopy() {
      try {
        await w.navigator.clipboard.writeText(this.self.public_key ?? '');
        this.say(t('srf-viz.app_servers.copied'));
      } catch {  // no clipboard over plain http from another device: select it, so that it can be copied by hand
        w.getSelection()?.selectAllChildren(this.querySelector('code')!);
      }
    }
  }

  return tagName;
};
