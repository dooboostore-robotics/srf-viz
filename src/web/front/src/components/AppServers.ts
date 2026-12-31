// <srf-viz-app-servers>: in the target picker, the servers (Apps) this viewer connects to: add one, take it away, connect, disconnect.
// The other way round, "connect to me" (rpc app/ask_to_connect): a server this viewer is attached to, or an App found or typed in the form, is asked to connect to this viewer.
// Both are always offered, with security on and off; what does not work says why.
// It is what PeerNetwork::add_server … do in the gateway (rpc app/add_server …), and with "also next time" also network.servers of the gateway's --config file.
import { Inject } from '@dooboostore/simple-boot';
import { createElement, elementDefine, eventClickDelegateLight, onConnectedAfter, onConnectedBefore, onConnectedBody, query, setInterval } from '@dooboostore/simple-web-component';
import { AppService } from '../services/AppService.ts';
import { ServiceService } from '../services/ServiceService.ts';
import { say, t, type Said } from '../utils/i18n.ts';

interface Server { name: string; address: string; connect: boolean; at?: string }
interface Info { servers?: Server[]; links?: { id: string; endpoint: string; dir: 'in' | 'out'; ready?: boolean }[] }
interface Self { security?: boolean; public_key?: string; config?: string }
/** not_kept: why it is not in the --config file */
interface Kept { not_kept?: string }
interface Discovered { apps?: Found[]; self_id?: string }
interface Found { name: string; host: string; port: number; auth?: boolean; id?: string }

const SURE_MS = 3000;
const ASK_MS = 15000;  // connects, asks, waits until the App came

export type AppServers = HTMLElement;

export default (w: Window) => {
  const tagName = 'srf-viz-app-servers';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AppServersImpl extends w.HTMLElement {
    private self: Self = {};
    private info: Info = {};
    private shown = '';
    private busy = '';  // the server that is being changed
    private sure = '';  // "Remove" was pressed once
    @query('.servers') private rows!: HTMLElement;
    private asking = false;  // the form asks the App to connect here, instead of connecting to it
    @query('.openers') private openers!: HTMLElement;
    @query('form') private form!: HTMLFormElement;
    @query('.found') private found!: HTMLElement;
    @query('.said') private said!: HTMLElement;
    @query('.anyway') private anyway!: HTMLElement;
    @query('.go') private go!: HTMLButtonElement;

    private services!: ServiceService;
    private apps!: AppService;

    @onConnectedBefore
    take(@Inject({ symbol: ServiceService.SYMBOL }) services: ServiceService, @Inject({ symbol: AppService.SYMBOL }) apps: AppService) { this.services = services; this.apps = apps; }

    /** asks this viewer itself */
    private call<Response>(name: string, request: object = {}, timeoutMs?: number) { return this.services.call<Response>(name, request, { timeoutMs, app: '' }); }

    @onConnectedBody
    render() {
      return `
        <div class="title">${t('srf-viz.app_servers.servers_this_viz_connects_to')}</div>
        <div class="servers"></div>
        <div class="openers"><button type="button" class="add">＋ ${t('srf-viz.app_servers.add_an_app')}</button><button type="button" class="ask">＋ ${t('srf-viz.app_servers.ask_an_app_to_connect_here')}</button></div>
        <form hidden autocomplete="off">
          <div class="found"></div>
          <label><span>${t('srf-viz.app_servers.address')}</span><input name="address" placeholder="192.168.0.20:9000" maxlength="262" required spellcheck="false"></label>
          <label><span>${t('srf-viz.app_servers.name')}</span><input name="name" placeholder="robot1" maxlength="255" spellcheck="false"></label>
          <label class="secure"><span>${t('srf-viz.app_servers.its_public_key')}</span><input name="public_key" placeholder="mC4v…8Xs=" spellcheck="false"></label>
          <label class="keep"><input name="keep" type="checkbox" checked><span class="keep-text"></span></label>
          <div class="secure mine"><span>${t('srf-viz.app_servers.give_it_this_key')}</span><code></code><button type="button" class="copy">${t('srf-viz.app_servers.copy')}</button></div>
          <div class="said" role="status"></div>
          <div class="buttons"><button type="submit" class="go"></button><button type="button" class="anyway" hidden>${t('srf-viz.app_servers.add_it_anyway')}</button><button type="button" class="cancel">${t('srf-viz.app_servers.cancel')}</button></div>
        </form>
      `;
    }

    @onConnectedAfter
    async start() {
      this.form.addEventListener('submit', (event) => { event.preventDefault(); if (this.asking) this.askTyped(); else this.add(true); });
      this.refresh();
      this.self = await this.call<Self>('viz/self').catch(() => ({}));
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
      const app = this.apps.self();
      if (!app) return;
      const info = await this.call<Info & { error?: string }>('app/info', { app }, 3000).catch(() => null);
      if (!info || info.error) return;
      this.info = info;
      this.showRows();
    }

    private stateOf(server: Server) {
      if (!server.connect) return 'off';
      return this.info.links?.some((link) => link.dir === 'out' && link.ready && link.endpoint === (server.at || server.address)) ? 'on' : 'trying';
    }

    private showRows() {
      const servers = (this.info.servers ?? []).map((server) => ({ ...server, state: this.stateOf(server) }));
      const shown = JSON.stringify([servers.map(({ name, address, at, state }) => [name, address, at, state]), this.busy, this.sure]);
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
          button(t('srf-viz.app_servers.connect_to_me'), () => this.ask({ name, address }), !!this.busy),
          state === 'off' ? button(t('srf-viz.app_servers.connect'), () => this.change('connect', name), !!this.busy) : button(t('srf-viz.app_servers.disconnect'), () => this.change('disconnect', name), !!this.busy),
          button(this.sure === name ? t('srf-viz.app_servers.really_remove') : t('srf-viz.app_servers.remove'), () => this.askRemove(name), !!this.busy));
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
        this.tell(await this.call<Kept>(`app/${what}_server`, { name }));
      } catch (error) {
        this.say(t('srf-viz.app_servers.failed', name, (error as Error).message), true);
      }
      this.busy = '';
      this.shown = '';
      this.refresh();
    }

    /** asks the App to connect to this viewer; true when it came */
    private async ask(app: { name: string; address: string; public_key?: string }) {
      const name = app.name || app.address;
      this.busy = name;
      this.showRows();
      this.say(t('srf-viz.app_servers.asking', name));
      let came = false;
      try {
        const { address } = await this.call<{ address: string }>('app/ask_to_connect', app, ASK_MS);
        came = true;
        if (!this.form.hidden) this.open(false);
        this.say(t('srf-viz.app_servers.it_came', name, address));
      } catch (error) {
        this.say(t('srf-viz.app_servers.failed', name, (error as Error).message), true);
      }
      this.busy = '';
      this.shown = '';
      this.refresh();
      return came;
    }
    private async askTyped() {
      if (this.go.disabled) return;
      this.go.disabled = true;
      if (await this.ask({ address: this.typed('address'), name: this.typed('name'), public_key: this.typed('public_key') })) this.form.reset();
      this.go.disabled = false;
    }

    private say(text: Said, bad = false) {
      this.said.classList.toggle('bad', bad);
      say(this.said, text);
      (this.form.hidden ? this.rows : this.go.parentElement!).before(this.said);  // next to what was pressed
    }
    private tell(answer: Kept) {
      if (answer.not_kept) this.say(t('srf-viz.app_servers.not_written', this.self.config ?? '', answer.not_kept), true);
      else this.say('');
    }

    @eventClickDelegateLight('.add')
    onAdd() { this.show(false); }

    @eventClickDelegateLight('.ask')
    onAsk() { this.show(true); }

    private show(asking: boolean) {
      this.asking = asking;
      say(this.go, asking ? t('srf-viz.app_servers.connect_to_me') : t('srf-viz.app_servers.connect'));
      this.querySelector<HTMLElement>('.keep')!.hidden = asking;
      this.open(true);
      this.field('address').focus();
      this.look();
    }

    @eventClickDelegateLight('.cancel')
    onCancel() { this.open(false); this.querySelector<HTMLElement>(this.asking ? '.ask' : '.add')!.focus(); }

    private open(on: boolean) {
      this.form.hidden = !on;
      this.openers.hidden = on;
      this.anyway.hidden = true;
      this.say('');
    }

    /** Apps that announce themselves on this network and are not connected here yet */
    private async look() {
      say(this.found, t('srf-viz.app_servers.looking'));
      const reply = await this.call<Discovered>('apps/discover', { seconds: 1.5 }, 8000).catch((): Discovered => ({}));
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

    private typed(name: string) { return this.field(name).value.trim(); }

    private async add(connect: boolean) {
      if (this.go.disabled) return;
      this.go.disabled = true;
      this.anyway.hidden = true;
      this.say(t('srf-viz.app_servers.connecting'));
      try {
        const answer = await this.call<Kept>('app/add_server', { address: this.typed('address'), name: this.typed('name'), public_key: this.typed('public_key'), keep: this.field('keep').checked, connect });
        this.form.reset();
        this.field('keep').checked = !!this.self.config;
        this.open(false);
        this.tell(answer);
      } catch (error) {
        this.say(t('srf-viz.app_servers.failed', this.typed('name') || this.typed('address'), (error as Error).message), true);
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
