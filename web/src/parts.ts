// The parts of the page that are SWC elements. app.js imports the built /parts.js before anything else runs.
import topicList from './topic-list.ts';
import topicWindow from './topic-window.ts';

for (const define of [topicList, topicWindow]) define(window);
