import axios, {
  AxiosError,
  type AxiosInstance,
  type InternalAxiosRequestConfig,
} from 'axios';
import { commonStrings } from '../strings/pt-br';

const baseURL =
  (import.meta.env.VITE_API_BASE_URL as string | undefined) ??
  'http://127.0.0.1:8001/api';

const timeout = Number(import.meta.env.VITE_API_TIMEOUT ?? 15000);

const AUTH_TOKEN_KEY = 'alimentador.auth_token';
const DEVICE_TOKEN_KEY = 'alimentador.device_token';

export const tokenStorage = {
  get(): string | null {
    return localStorage.getItem(AUTH_TOKEN_KEY);
  },
  set(token: string): void {
    localStorage.setItem(AUTH_TOKEN_KEY, token);
  },
  clear(): void {
    localStorage.removeItem(AUTH_TOKEN_KEY);
  },
};

export const deviceTokenStorage = {
  get(): string | null {
    return localStorage.getItem(DEVICE_TOKEN_KEY);
  },
  set(token: string): void {
    localStorage.setItem(DEVICE_TOKEN_KEY, token);
  },
  clear(): void {
    localStorage.removeItem(DEVICE_TOKEN_KEY);
  },
};

/**
 * Spec 006 (REQ-AUTH-05): evento disparado quando a API recusa o token do usuário
 * (expirado ou revogado). O AuthProvider escuta e encerra a sessão.
 */
export const SESSION_EXPIRED_EVENT = 'alimentador:session-expired';

export const api: AxiosInstance = axios.create({
  baseURL,
  timeout,
  headers: {
    Accept: 'application/json',
    'Content-Type': 'application/json',
  },
});

api.interceptors.request.use((config: InternalAxiosRequestConfig) => {
  const token = tokenStorage.get();
  if (token && config.headers) {
    config.headers.Authorization = `Bearer ${token}`;
  }
  return config;
});

export interface ApiErrorPayload {
  message: string;
  errors?: Record<string, string[]>;
  status: number;
}

api.interceptors.response.use(
  (response) => response,
  (error: AxiosError<{ message?: string; errors?: Record<string, string[]> }>) => {
    if (error.response?.status === 401) {
      tokenStorage.clear();
      window.dispatchEvent(new Event(SESSION_EXPIRED_EVENT));
    }

    const payload: ApiErrorPayload = {
      message:
        error.response?.data?.message ??
        error.message ??
        commonStrings.apiCommunicationError,
      errors: error.response?.data?.errors,
      status: error.response?.status ?? 0,
    };

    return Promise.reject(payload);
  },
);

/**
 * Spec 011 (REQ-E2E-03): mensagem de um erro vindo da API ou do app.
 * O interceptor acima rejeita com um objeto simples ({ message, status }), não com um Error;
 * quem só testava `instanceof Error` caía sempre no texto genérico.
 */
export function errorMessage(error: unknown, fallback: string): string {
  if (error instanceof Error && error.message) return error.message;
  if (
    typeof error === 'object' &&
    error !== null &&
    'message' in error &&
    typeof (error as { message: unknown }).message === 'string' &&
    (error as { message: string }).message !== ''
  ) {
    return (error as { message: string }).message;
  }
  return fallback;
}

export const deviceApi: AxiosInstance = axios.create({
  baseURL,
  timeout,
  headers: {
    Accept: 'application/json',
    'Content-Type': 'application/json',
  },
});

deviceApi.interceptors.request.use((config: InternalAxiosRequestConfig) => {
  const token = deviceTokenStorage.get();
  if (token && config.headers) {
    config.headers['X-Device-Token'] = token;
  }
  return config;
});

deviceApi.interceptors.response.use(
  (response) => response,
  (error: AxiosError<{ message?: string; errors?: Record<string, string[]> }>) => {
    const payload: ApiErrorPayload = {
      message:
        error.response?.data?.message ??
        error.message ??
        commonStrings.apiCommunicationError,
      errors: error.response?.data?.errors,
      status: error.response?.status ?? 0,
    };

    return Promise.reject(payload);
  },
);

export default api;
