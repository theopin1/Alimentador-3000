import { describe, expect, it } from 'vitest';
import { formatAlertType, getSeverityInfo } from './alertUtils';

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

// Spec 011, AC-E2E-05: todos os tipos de alerta da API têm título em português.
describe('formatAlertType', () => {
  it.each([
    ['low_reservoir', 'Reservatório baixo'],
    ['high_temperature', 'Temperatura alta'],
    ['high_humidity', 'Umidade alta'],
    ['device_offline', 'Dispositivo offline'],
    ['feeding_failed', 'Falha na alimentação'],
  ])('AC-E2E-05: %s aparece como "%s"', (type, title) => {
    expect(formatAlertType(type)).toBe(title);
  });
});
