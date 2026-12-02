import { setupServer } from 'msw/node';

/** URL base da API nos testes (o mesmo padrão de services/api.ts). */
export const API = 'http://127.0.0.1:8001/api';

/** Servidor MSW compartilhado; cada teste registra seus handlers com server.use(). */
export const server = setupServer();
