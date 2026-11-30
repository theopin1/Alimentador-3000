import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { describe, expect, it } from 'vitest';
import type { Device } from '../../../services/types';
import { deviceDetailStrings } from '../../../strings/pt-br';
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
});
