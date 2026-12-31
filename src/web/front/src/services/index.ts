import actionServiceFactory from './ActionService.ts';
import appServiceFactory from './AppService.ts';
import displayServiceFactory from './DisplayService.ts';
import drawingServiceFactory from './DrawingService.ts';
import languageServiceFactory from './LanguageService.ts';
import robotModelServiceFactory from './RobotModelService.ts';
import serviceServiceFactory from './ServiceService.ts';
import targetServiceFactory from './TargetService.ts';
import topicServiceFactory from './TopicService.ts';

export const serviceFactories: ((container: symbol) => unknown)[] = [languageServiceFactory, appServiceFactory, targetServiceFactory, topicServiceFactory, serviceServiceFactory, actionServiceFactory, drawingServiceFactory, displayServiceFactory, robotModelServiceFactory];
