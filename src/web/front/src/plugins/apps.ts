import { type AppsHost } from './apps/AppsHost.ts';
import { AppsPlugin } from './apps/AppsPlugin.ts';

export default { apps: (host: AppsHost) => new AppsPlugin(host) };
