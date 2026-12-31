import addressRepositoryFactory from './AddressRepository.ts';
import gatewayRepositoryFactory from './GatewayRepository.ts';
import languageRepositoryFactory from './LanguageRepository.ts';
import meshRepositoryFactory from './MeshRepository.ts';

export const repositoryFactories: ((container: symbol) => unknown)[] = [addressRepositoryFactory, gatewayRepositoryFactory, languageRepositoryFactory, meshRepositoryFactory];
