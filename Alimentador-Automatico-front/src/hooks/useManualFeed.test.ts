import { act, renderHook } from '@testing-library/react';
import { http, HttpResponse } from 'msw';
import { describe, expect, it } from 'vitest';
import { API, server } from '../test/server';
import { useManualFeed } from './useManualFeed';

const pendingEvent = {
  id: 9,
  device_id: 1,
  schedule_id: null,
  trigger_type: 'manual',
  portion_grams: 50,
  status: 'pending',
  executed_at: null,
  created_at: '2026-12-01T12:00:00Z',
};

function respondWith(status: number, body: object) {
  server.use(http.post(`${API}/v1/devices/1/feed`, () => HttpResponse.json(body, { status })));
}

describe('useManualFeed (spec 004)', () => {
  it('AC-FEED-20: 202 vira resultado "sent" com o evento pendente', async () => {
    respondWith(202, { message: 'Comando enviado ao alimentador.', event: pendingEvent });
    const { result } = renderHook(() => useManualFeed());

    let outcome: Awaited<ReturnType<typeof result.current.feed>> | undefined;
    await act(async () => {
      outcome = await result.current.feed(1);
    });

    expect(outcome).toEqual({ status: 'sent', event: pendingEvent });
  });

  it('AC-FEED-21: 409 vira resultado "alreadyPending" com a mensagem da API', async () => {
    const message = 'Já existe uma alimentação aguardando o alimentador.';
    respondWith(409, { message, event: pendingEvent });
    const { result } = renderHook(() => useManualFeed());

    let outcome: Awaited<ReturnType<typeof result.current.feed>> | undefined;
    await act(async () => {
      outcome = await result.current.feed(1);
    });

    expect(outcome).toEqual({ status: 'alreadyPending', message });
  });

  it('outros erros são relançados com a mensagem da API e a causa original', async () => {
    respondWith(500, { message: 'Erro interno.' });
    const { result } = renderHook(() => useManualFeed());

    let error: unknown;
    await act(async () => {
      error = await result.current.feed(1).catch((e: unknown) => e);
    });

    expect(error).toBeInstanceOf(Error);
    expect((error as Error).message).toBe('Erro interno.');
    expect((error as Error).cause).toMatchObject({ status: 500 });
  });
});
