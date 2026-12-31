import { DiagnosticsPlugin, type DiagnosticsHost } from './diagnostics/DiagnosticsPlugin.ts';

export default { diagnostics: (host: DiagnosticsHost) => new DiagnosticsPlugin(host) };
