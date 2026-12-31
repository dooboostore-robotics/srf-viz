import topicServiceFactory from './TopicService.ts';

export const serviceFactories: ((container: symbol) => unknown)[] = [topicServiceFactory];
