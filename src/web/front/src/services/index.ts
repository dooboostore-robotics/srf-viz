import actionServiceFactory from './ActionService.ts';
import appServiceFactory from './AppService.ts';
import displayServiceFactory from './DisplayService.ts';
import drawingServiceFactory from './DrawingService.ts';
import drawnAppServiceFactory from './DrawnAppService.ts';
import followServiceFactory from './FollowService.ts';
import languageServiceFactory from './LanguageService.ts';
import mapSceneServiceFactory from './MapSceneService.ts';
import noticeServiceFactory from './NoticeService.ts';
import overlayServiceFactory from './OverlayService.ts';
import pluginServiceFactory from './PluginService.ts';
import robotModelServiceFactory from './RobotModelService.ts';
import serviceServiceFactory from './ServiceService.ts';
import targetServiceFactory from './TargetService.ts';
import topicCatalogServiceFactory from './TopicCatalogService.ts';
import topicServiceFactory from './TopicService.ts';
import viewServiceFactory from './ViewService.ts';

export const serviceFactories: ((container: symbol) => unknown)[] = [languageServiceFactory, noticeServiceFactory, viewServiceFactory, appServiceFactory, targetServiceFactory, topicServiceFactory, serviceServiceFactory, actionServiceFactory, drawingServiceFactory, displayServiceFactory, followServiceFactory, drawnAppServiceFactory, overlayServiceFactory, mapSceneServiceFactory, robotModelServiceFactory, topicCatalogServiceFactory, pluginServiceFactory];
