import { act, renderHook, waitFor } from '@testing-library/react';
import { http, HttpResponse } from 'msw';
import type { ReactNode } from 'react';
import { describe, expect, it } from 'vitest';
import { useAuth } from '../hooks/useAuth';
import { tokenStorage } from '../services/api';
import { deviceService } from '../services/device.service';
import { API, server } from '../test/server';
import { AuthProvider } from './AuthContext';

const wrapper = ({ children }: { children: ReactNode }) => <AuthProvider>{children}</AuthProvider>;

// Spec 006, AC-AUTH-10: um 401 da API encerra a sessão no app.
describe('AuthProvider', () => {
  it('AC-AUTH-10: 401 numa chamada autenticada desloga o usuário', async () => {
    tokenStorage.set('token-valido');
    server.use(
      http.get(`${API}/v1/auth/user`, () => HttpResponse.json({ user: { id: 1, name: 'Ana', email: 'ana@email.com' } })),
      http.get(`${API}/v1/devices`, () => HttpResponse.json({ message: 'Unauthenticated.' }, { status: 401 })),
    );

    const { result } = renderHook(() => useAuth(), { wrapper });
    await waitFor(() => expect(result.current.isAuthenticated).toBe(true));

    await act(async () => {
      await deviceService.list().catch(() => undefined);
    });

    expect(tokenStorage.get()).toBeNull();
    await waitFor(() => expect(result.current.isAuthenticated).toBe(false));
  });
});
