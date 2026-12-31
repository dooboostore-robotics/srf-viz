import gatewayRepositoryFactory from './GatewayRepository.ts';

export const repositoryFactories: ((container: symbol) => unknown)[] = [gatewayRepositoryFactory];
