import { describe, expect, it } from 'vitest';
import { getSeverityInfo } from './alertUtils';

// Spec 002, AC-TEL-16: severidades que a API manda (info, warning, critical).
describe('getSeverityInfo', () => {
  it.each([
    ['info', 'Informativo'],
    ['warning', 'Atenção'],
    ['critical', 'Crítico'],
  ])('AC-TEL-16: %s aparece como "%s"', (severity, label) => {
    expect(getSeverityInfo(severity).label).toBe(label);
  });
});
