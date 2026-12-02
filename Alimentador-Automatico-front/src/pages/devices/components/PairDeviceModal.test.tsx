import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { afterEach, describe, expect, it, vi } from 'vitest';
import { ToastProvider } from '../../../contexts/ToastContext';
import { devicesStrings } from '../../../strings/pt-br';
import { PairDeviceModal } from './PairDeviceModal';

function renderModal(isOpen: boolean) {
  return render(
    <ToastProvider>
      <PairDeviceModal isOpen={isOpen} onClose={() => {}} />
    </ToastProvider>,
  );
}

// Spec 011: o modal de pareamento na lista de alimentadores.
describe('PairDeviceModal', () => {
  afterEach(() => vi.restoreAllMocks());

  it('AC-E2E-01: fechado, não entra em laço de renderização', async () => {
    const errors = vi.spyOn(console, 'error').mockImplementation(() => {});

    renderModal(false);
    await new Promise((resolve) => setTimeout(resolve, 50));

    const loops = errors.mock.calls.filter((call) => String(call[0]).includes('Maximum update depth'));
    expect(loops).toHaveLength(0);
  });

  it('AC-E2E-02: reabre com o formulário vazio', async () => {
    const user = userEvent.setup();
    const wrap = (isOpen: boolean) => (
      <ToastProvider>
        <PairDeviceModal isOpen={isOpen} onClose={() => {}} />
      </ToastProvider>
    );
    const { rerender } = render(wrap(true));
    await user.type(screen.getByLabelText(devicesStrings.pair.serialCodeLabel), 'ABCD1234');

    rerender(wrap(false));
    rerender(wrap(true));

    expect(screen.getByLabelText(devicesStrings.pair.serialCodeLabel)).toHaveValue('');
  });
});
