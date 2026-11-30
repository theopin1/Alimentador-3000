import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { describe, expect, it, vi } from 'vitest';
import { deviceDetailStrings } from '../../../strings/pt-br';
import { ScheduleFormModal } from './ScheduleFormModal';

// Spec 003, AC-SCH-11: a porção é validada no app com os mesmos limites da API.
describe('ScheduleFormModal', () => {
  it.each(['5', '600'])('AC-SCH-11: %s g mostra o erro e não envia', async (grams) => {
    const user = userEvent.setup();
    const onSubmit = vi.fn().mockResolvedValue(undefined);
    render(<ScheduleFormModal isOpen onClose={() => {}} onSubmit={onSubmit} />);

    const portion = screen.getByLabelText(deviceDetailStrings.scheduleForm.portionLabel);
    await user.clear(portion);
    await user.type(portion, grams);
    await user.click(screen.getByRole('button', { name: deviceDetailStrings.scheduleForm.submitCreate }));

    expect(await screen.findByRole('alert')).toHaveTextContent('Informe uma porção entre 10 e 500 g.');
    expect(onSubmit).not.toHaveBeenCalled();
  });

  it('AC-SCH-11: 40 g é enviado', async () => {
    const user = userEvent.setup();
    const onSubmit = vi.fn().mockResolvedValue(undefined);
    render(<ScheduleFormModal isOpen onClose={() => {}} onSubmit={onSubmit} />);

    const portion = screen.getByLabelText(deviceDetailStrings.scheduleForm.portionLabel);
    await user.clear(portion);
    await user.type(portion, '40');
    await user.click(screen.getByRole('button', { name: deviceDetailStrings.scheduleForm.submitCreate }));

    expect(onSubmit).toHaveBeenCalledWith(expect.objectContaining({ portion_grams: 40 }));
  });
});
