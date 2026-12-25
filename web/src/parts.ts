// The parts of the page that are SWC elements. app.js imports the built /parts.js before anything else runs.
import topicWindow from './topic-window.ts';

for (const define of [topicWindow]) define(window);
