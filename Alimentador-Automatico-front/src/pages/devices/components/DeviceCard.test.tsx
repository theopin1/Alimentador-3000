import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { http, HttpResponse } from 'msw';
import { describe, expect, it } from 'vitest';
import { ToastProvider } from '../../../contexts/ToastContext';
import type { Device } from '../../../services/types';
import { devicesStrings } from '../../../strings/pt-br';
import { API, server } from '../../../test/server';
import { DeviceCard } from './DeviceCard';

const device = { id: 1, name: 'Rex', latest_telemetry: null } as unknown as Device;

async function confirmFeed() {
  const user = userEvent.setup();
  render(
    <ToastProvider>
      <DeviceCard device={device} />
    </ToastProvider>,
  );
  await user.click(screen.getByRole('button', { name: devicesStrings.card.feedAriaLabel }));
  await user.click(screen.getByRole('button', { name: 'Liberar agora' }));
}

describe('DeviceCard: liberar comida (spec 004)', () => {
  it('AC-FEED-20: avisa que o comando foi enviado, não que a comida foi liberada', async () => {
    server.use(
      http.post(`${API}/v1/devices/1/feed`, () =>
        HttpResponse.json({ message: 'Comando enviado ao alimentador.', event: { id: 9, status: 'pending' } }, { status: 202 }),
      ),
    );

    await confirmFeed();

    expect(
      await screen.findByText('Comando enviado. O alimentador Rex vai liberar a comida em instantes.'),
    ).toBeInTheDocument();
    expect(screen.queryByText(/foi liberada/)).not.toBeInTheDocument();
  });

  it('AC-FEED-21: com 409, mostra a mensagem da API como aviso', async () => {
    const message = 'Já existe uma alimentação aguardando o alimentador.';
    server.use(
      http.post(`${API}/v1/devices/1/feed`, () => HttpResponse.json({ message }, { status: 409 })),
    );

    await confirmFeed();

    expect(await screen.findByText(message)).toBeInTheDocument();
    expect(screen.queryByText('Não foi possível liberar a comida. Tente novamente.')).not.toBeInTheDocument();
  });

  it.each([
    [true, 'Online'],
    [false, 'Offline'],
  ])('AC-DEV-08: is_online %s aparece como "%s"', (isOnline, label) => {
    render(
      <ToastProvider>
        <DeviceCard device={{ ...device, is_online: isOnline } as Device} />
      </ToastProvider>,
    );

    expect(screen.getByText(label)).toBeInTheDocument();
  });

  it('liberação manual: envia a quantidade escolhida', async () => {
    let body: unknown = null;
    server.use(
      http.post(`${API}/v1/devices/1/feed`, async ({ request }) => {
        body = await request.json();
        return HttpResponse.json({ message: 'ok', event: { id: 9, status: 'pending' } }, { status: 202 });
      }),
    );
    const user = userEvent.setup();
    render(
      <ToastProvider>
        <DeviceCard device={device} />
      </ToastProvider>,
    );

    await user.click(screen.getByRole('button', { name: devicesStrings.card.feedAriaLabel }));
    await user.click(screen.getByRole('button', { name: '30 g' }));
    await user.click(screen.getByRole('button', { name: 'Liberar agora' }));

    await screen.findByText('Comando enviado. O alimentador Rex vai liberar a comida em instantes.');
    expect(body).toEqual({ portion_grams: 30 });
  });

  it('liberação manual: sem escolher, envia 10 g', async () => {
    let body: unknown = null;
    server.use(
      http.post(`${API}/v1/devices/1/feed`, async ({ request }) => {
        body = await request.json();
        return HttpResponse.json({ message: 'ok', event: { id: 9, status: 'pending' } }, { status: 202 });
      }),
    );

    await confirmFeed();

    await screen.findByText('Comando enviado. O alimentador Rex vai liberar a comida em instantes.');
    expect(body).toEqual({ portion_grams: 10 });
  });

  it('liberação manual: quantidade fora de 10–500 g mostra erro e não envia', async () => {
    let called = false;
    server.use(
      http.post(`${API}/v1/devices/1/feed`, () => {
        called = true;
        return HttpResponse.json({}, { status: 202 });
      }),
    );
    const user = userEvent.setup();
    render(
      <ToastProvider>
        <DeviceCard device={device} />
      </ToastProvider>,
    );

    await user.click(screen.getByRole('button', { name: devicesStrings.card.feedAriaLabel }));
    const input = screen.getByLabelText('Quantidade (g)');
    await user.clear(input);
    await user.type(input, '5');
    await user.click(screen.getByRole('button', { name: 'Liberar agora' }));

    expect(await screen.findByText('Escolha entre 10 g e 500 g.')).toBeInTheDocument();
    expect(called).toBe(false);
  });
});
