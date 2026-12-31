import addressRepositoryFactory from './AddressRepository.ts';
import gatewayRepositoryFactory from './GatewayRepository.ts';
import languageRepositoryFactory from './LanguageRepository.ts';

export const repositoryFactories: ((container: symbol) => unknown)[] = [addressRepositoryFactory, gatewayRepositoryFactory, languageRepositoryFactory];
