import { renderHook, waitFor } from '@testing-library/react';
import { http, HttpResponse } from 'msw';
import { describe, expect, it } from 'vitest';
import { API, server } from '../test/server';
import { useDeviceDetail } from './useDeviceDetail';

const pending = { id: 2, status: 'pending', trigger_type: 'manual', executed_at: null, created_at: '2026-12-01T12:00:00Z' };
const lastSuccess = { id: 1, status: 'success', trigger_type: 'scheduled', executed_at: '2026-12-01T11:00:05Z', created_at: '2026-12-01T11:00:06Z' };

function page(data: object[]) {
  return { data, current_page: 1, last_page: 1, per_page: 1, total: data.length };
}

describe('useDeviceDetail (spec 009)', () => {
  it('AC-HIST-13: "Última alimentação" é a refeição concluída mais recente', async () => {
    server.use(
      http.get(`${API}/v1/devices/1`, () => HttpResponse.json({ device: { id: 1, name: 'Rex' } })),
      http.get(`${API}/v1/devices/1/telemetry/latest`, () => HttpResponse.json({ reading: null })),
      // Sem filtro, a API devolve o pedido pendente primeiro; com status=success, só a refeição concluída.
      http.get(`${API}/v1/devices/1/events`, ({ request }) => {
        const status = new URL(request.url).searchParams.get('status');
        return HttpResponse.json(page(status === 'success' ? [lastSuccess] : [pending]));
      }),
    );

    const { result } = renderHook(() => useDeviceDetail(1));

    await waitFor(() => expect(result.current.isLoading).toBe(false));
    expect(result.current.latestFeeding).toMatchObject({ id: 1, status: 'success' });
  });
});
