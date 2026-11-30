import { describe, expect, it } from 'vitest';
import { getStatusBadge } from './historyUtils';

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
