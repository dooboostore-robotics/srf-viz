import actionServiceFactory from './ActionService.ts';
import appServiceFactory from './AppService.ts';
import serviceServiceFactory from './ServiceService.ts';
import topicServiceFactory from './TopicService.ts';

export const serviceFactories: ((container: symbol) => unknown)[] = [appServiceFactory, topicServiceFactory, serviceServiceFactory, actionServiceFactory];
