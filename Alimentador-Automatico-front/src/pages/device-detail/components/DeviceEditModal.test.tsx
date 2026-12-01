import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { http, HttpResponse } from 'msw';
import { describe, expect, it } from 'vitest';
import type { Device } from '../../../services/types';
import { commonStrings, deviceDetailStrings } from '../../../strings/pt-br';
import { API, server } from '../../../test/server';
import { DeviceEditModal } from './DeviceEditModal';

const rex = { id: 1, name: 'Rex', location_lat: null, location_lng: null } as unknown as Device;

// Spec 010 (caracterização): o que foi digitado e cancelado não volta na próxima abertura.
describe('DeviceEditModal', () => {
  it('AC-FORM-03: reabre com o nome atual depois de cancelar uma edição', async () => {
    const user = userEvent.setup();
    const { rerender } = render(<DeviceEditModal isOpen onClose={() => {}} device={rex} />);
    const name = screen.getByLabelText(deviceDetailStrings.editModal.nameLabel);
    expect(name).toHaveValue('Rex');

    await user.clear(name);
    await user.type(name, 'Outro nome');
    rerender(<DeviceEditModal isOpen={false} onClose={() => {}} device={rex} />);
    rerender(<DeviceEditModal isOpen onClose={() => {}} device={rex} />);

    expect(screen.getByLabelText(deviceDetailStrings.editModal.nameLabel)).toHaveValue('Rex');
  });

  // Spec 011: a recusa da API aparece com a mensagem dela, não com o texto genérico.
  it('AC-E2E-04: mostra a mensagem que a API mandou ao recusar', async () => {
    const user = userEvent.setup();
    server.use(
      http.put(`${API}/v1/devices/1`, () => HttpResponse.json({ message: 'O nome é muito longo.' }, { status: 422 })),
    );
    render(<DeviceEditModal isOpen onClose={() => {}} device={rex} />);

    await user.click(screen.getByRole('button', { name: commonStrings.save }));

    expect(await screen.findByRole('alert')).toHaveTextContent('O nome é muito longo.');
  });
});
