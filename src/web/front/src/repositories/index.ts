import gatewayRepositoryFactory from './GatewayRepository.ts';
import languageRepositoryFactory from './LanguageRepository.ts';

export const repositoryFactories: ((container: symbol) => unknown)[] = [gatewayRepositoryFactory, languageRepositoryFactory];
