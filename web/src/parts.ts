// The parts of the page that are SWC elements. app.js imports the built /parts.js before anything else runs.
import diagnostics from './diagnostics.ts';
import displayList from './display-list.ts';
import toast from './toast.ts';
import topicList from './topic-list.ts';
import topicWindow from './topic-window.ts';
import viewTabs from './view-tabs.ts';
import viewTools from './view-tools.ts';

for (const define of [diagnostics, displayList, toast, topicList, topicWindow, viewTabs, viewTools]) define(window);
