import addressRepositoryFactory from './AddressRepository.ts';
import gatewayRepositoryFactory from './GatewayRepository.ts';
import languageRepositoryFactory from './LanguageRepository.ts';
import meshRepositoryFactory from './MeshRepository.ts';
import pluginRepositoryFactory from './PluginRepository.ts';
import viewRepositoryFactory from './ViewRepository.ts';

export const repositoryFactories: ((container: symbol) => unknown)[] = [addressRepositoryFactory, gatewayRepositoryFactory, languageRepositoryFactory, meshRepositoryFactory, pluginRepositoryFactory, viewRepositoryFactory];
