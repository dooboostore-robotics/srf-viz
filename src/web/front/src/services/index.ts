import actionServiceFactory from './ActionService.ts';
import serviceServiceFactory from './ServiceService.ts';
import topicServiceFactory from './TopicService.ts';

export const serviceFactories: ((container: symbol) => unknown)[] = [topicServiceFactory, serviceServiceFactory, actionServiceFactory];
