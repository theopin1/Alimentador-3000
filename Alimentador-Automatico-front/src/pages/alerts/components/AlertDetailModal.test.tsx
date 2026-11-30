import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { describe, expect, it, vi } from 'vitest';
import type { Alert } from '../../../services/types';
import { alertsStrings } from '../../../strings/pt-br';
import { AlertDetailModal } from './AlertDetailModal';

function makeAlert(id: number): Alert {
  return {
    id,
    device_id: 1,
    type: 'low_reservoir',
    message: `Alerta ${id}`,
    severity: 'critical',
    is_read: false,
    resolved_at: null,
    created_at: '2026-12-01T10:00:00Z',
  } as Alert;
}

// Spec 010 (caracterização): indicadores de carregamento não ficam presos entre aberturas.
describe('AlertDetailModal', () => {
  it('AC-FORM-04: reabrir para outro alerta não mostra "marcando como lido"', async () => {
    const user = userEvent.setup();
    const neverEnds = new Promise<void>(() => {});
    const props = { onClose: () => {}, onMarkAsRead: vi.fn(() => neverEnds), onResolve: vi.fn() };
    const { rerender } = render(<AlertDetailModal {...props} isOpen alert={makeAlert(1)} />);

    await user.click(screen.getByRole('checkbox'));
    expect(screen.getByText(alertsStrings.detail.markingAsRead)).toBeInTheDocument();

    rerender(<AlertDetailModal {...props} isOpen={false} alert={makeAlert(1)} />);
    rerender(<AlertDetailModal {...props} isOpen alert={makeAlert(2)} />);

    expect(screen.queryByText(alertsStrings.detail.markingAsRead)).not.toBeInTheDocument();
    expect(screen.getByText(alertsStrings.detail.markAsRead)).toBeInTheDocument();
  });
});
