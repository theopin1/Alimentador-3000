import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { describe, expect, it, vi } from 'vitest';
import type { FeedingSchedule } from '../../../services/types';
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

  it('AC-SCH-13: minutos fora de 5 em 5 mostram o erro e não enviam', async () => {
    const user = userEvent.setup();
    const onSubmit = vi.fn().mockResolvedValue(undefined);
    render(<ScheduleFormModal isOpen onClose={() => {}} onSubmit={onSubmit} />);

    const time = screen.getByLabelText(deviceDetailStrings.scheduleForm.timeAriaLabel);
    await user.clear(time);
    await user.type(time, '08:03');
    await user.click(screen.getByRole('button', { name: deviceDetailStrings.scheduleForm.submitCreate }));

    expect(await screen.findByRole('alert')).toHaveTextContent(
      'Escolha um horário com minutos de 5 em 5 (ex.: 08:30, 08:35, 08:40).',
    );
    expect(onSubmit).not.toHaveBeenCalled();
    expect(time).toHaveAttribute('step', '300');
  });

  it('AC-E2E-03: mostra a mensagem que a API mandou ao recusar', async () => {
    const user = userEvent.setup();
    const onSubmit = vi.fn().mockRejectedValue({ message: 'Já existe um agendamento neste horário.', status: 422 });
    render(<ScheduleFormModal isOpen onClose={() => {}} onSubmit={onSubmit} />);

    await user.click(screen.getByRole('button', { name: deviceDetailStrings.scheduleForm.submitCreate }));

    expect(await screen.findByRole('alert')).toHaveTextContent('Já existe um agendamento neste horário.');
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

// Spec 010: o formulário reabre com os dados certos (caracterização: passa antes e depois).
const lunch = {
  id: 7,
  device_id: 1,
  scheduled_time: '12:30',
  portion_grams: 40,
  days_of_week: [1],
  is_active: true,
  created_at: '',
  updated_at: '',
} as FeedingSchedule;

const strings = deviceDetailStrings.scheduleForm;

describe('ScheduleFormModal: estado a cada abertura (spec 010)', () => {
  it('AC-FORM-01: abre com os dados do agendamento em edição', () => {
    render(<ScheduleFormModal isOpen onClose={() => {}} onSubmit={vi.fn()} schedule={lunch} />);

    expect(screen.getByLabelText(strings.timeAriaLabel)).toHaveValue('12:30');
    expect(screen.getByLabelText(strings.portionLabel)).toHaveValue(40);
    expect(screen.getByRole('button', { name: 'Segunda' })).toHaveAttribute('aria-pressed', 'true');
    expect(screen.getByLabelText(strings.activeLabel)).toBeChecked();
  });

  it('AC-FORM-02: depois de editar, abrir para um novo mostra os padrões e sem erro', async () => {
    const user = userEvent.setup();
    const onSubmit = vi.fn();
    const { rerender } = render(
      <ScheduleFormModal isOpen onClose={() => {}} onSubmit={onSubmit} schedule={lunch} />,
    );
    const portion = screen.getByLabelText(strings.portionLabel);
    await user.clear(portion);
    await user.type(portion, '5');
    await user.click(screen.getByRole('button', { name: strings.submitEdit }));
    expect(screen.getByRole('alert')).toBeInTheDocument();

    rerender(<ScheduleFormModal isOpen={false} onClose={() => {}} onSubmit={onSubmit} schedule={lunch} />);
    rerender(<ScheduleFormModal isOpen onClose={() => {}} onSubmit={onSubmit} schedule={null} />);

    expect(screen.getByLabelText(strings.timeAriaLabel)).toHaveValue('08:00');
    expect(screen.getByLabelText(strings.portionLabel)).toHaveValue(20);
    expect(screen.getByRole('button', { name: 'Segunda' })).toHaveAttribute('aria-pressed', 'false');
    expect(screen.getByLabelText(strings.activeLabel)).toBeChecked();
    expect(screen.queryByRole('alert')).not.toBeInTheDocument();
  });

  it('AC-FORM-08: ao fechar, o conteúdo continua na tela durante a animação', () => {
    const { rerender } = render(
      <ScheduleFormModal isOpen onClose={() => {}} onSubmit={vi.fn()} schedule={lunch} />,
    );

    rerender(<ScheduleFormModal isOpen={false} onClose={() => {}} onSubmit={vi.fn()} schedule={lunch} />);

    expect(screen.getByDisplayValue('12:30')).toBeInTheDocument();
  });
});
