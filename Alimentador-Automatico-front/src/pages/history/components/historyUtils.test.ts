import { describe, expect, it } from 'vitest';
import { formatTriggerType, getStatusBadge } from './historyUtils';

// Spec 004, AC-FEED-22: rótulos dos status de alimentação vindos da API.
describe('getStatusBadge', () => {
  it.each([
    ['pending', 'Pendente'],
    ['success', 'Concluída'],
    ['failed', 'Falhou'],
    ['timeout', 'Não respondeu'],
  ])('AC-FEED-22: %s aparece como "%s"', (status, label) => {
    expect(getStatusBadge(status).label).toBe(label);
  });
});

// Spec 009, AC-HIST-14: origem das refeições agendadas mostra o horário do agendamento.
describe('formatTriggerType', () => {
  it('AC-HIST-14: agendada com agendamento mostra o horário', () => {
    expect(formatTriggerType('scheduled', { id: 5, scheduled_time: '08:00:00' })).toBe('Agendada · 08:00');
  });

  it('AC-HIST-14: agendada sem agendamento (apagado) mostra só "Agendada"', () => {
    expect(formatTriggerType('scheduled', null)).toBe('Agendada');
    expect(formatTriggerType('scheduled')).toBe('Agendada');
  });

  it('manual não muda', () => {
    expect(formatTriggerType('manual', null)).toBe('Manual');
  });
});
