import hostPage from './HostPage.ts';
import hostRobot from './HostRobot.ts';
import hostScene from './HostScene.ts';
import hostTargets from './HostTargets.ts';
import hostTopics from './HostTopics.ts';
import hostViews from './HostViews.ts';

export const hostFactories: ((container: symbol) => unknown)[] = [hostTopics, hostTargets, hostViews, hostScene, hostRobot, hostPage];
