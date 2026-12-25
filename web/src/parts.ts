// The parts of the page that are SWC elements. app.js imports the built /parts.js before anything else runs.
import diagnostics from './diagnostics.ts';
import displayList from './display-list.ts';
import topicList from './topic-list.ts';
import topicWindow from './topic-window.ts';

for (const define of [diagnostics, displayList, topicList, topicWindow]) define(window);
