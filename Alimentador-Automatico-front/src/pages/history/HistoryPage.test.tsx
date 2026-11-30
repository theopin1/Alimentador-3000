import { render, waitFor } from '@testing-library/react';
import { http, HttpResponse } from 'msw';
import { describe, expect, it } from 'vitest';
import { AuthProvider } from '../../contexts/AuthContext';
import { ToastProvider } from '../../contexts/ToastContext';
import { API, server } from '../../test/server';
import { HistoryPage } from './HistoryPage';

const devices = [
  { id: 1, name: 'Rex', latest_telemetry: null },
  { id: 2, name: 'Bob', latest_telemetry: null },
];
const emptyPage = { data: [], current_page: 1, last_page: 1, per_page: 30, total: 0 };

/** Registra de quais alimentadores a página pediu o histórico. */
function mockApi(): number[] {
  const requested: number[] = [];
  server.use(
    http.get(`${API}/v1/devices`, () => HttpResponse.json({ devices })),
    http.get(`${API}/v1/devices/:id/events`, ({ params }) => {
      requested.push(Number(params.id));
      return HttpResponse.json(emptyPage);
    }),
    http.get(`${API}/v1/alerts`, () => HttpResponse.json(emptyPage)),
  );
  return requested;
}

function renderPage(initialDeviceId?: number) {
  return render(
    <AuthProvider>
      <ToastProvider>
        <HistoryPage onNavigate={() => {}} initialDeviceId={initialDeviceId} />
      </ToastProvider>
    </AuthProvider>,
  );
}

// Spec 010 (caracterização): qual alimentador o histórico mostra ao abrir.
describe('HistoryPage', () => {
  it('AC-FORM-05: sem alimentador inicial, mostra o primeiro da lista', async () => {
    const requested = mockApi();
    renderPage();

    await waitFor(() => expect(requested).toContain(1));
    expect(requested).not.toContain(2);
  });

  it('AC-FORM-06: com alimentador inicial, mostra ele mesmo não sendo o primeiro', async () => {
    const requested = mockApi();
    renderPage(2);

    await waitFor(() => expect(requested).toContain(2));
    expect(requested).not.toContain(1);
  });
});
