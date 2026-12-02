import type { ShowToastOptions } from '../contexts/toast-context';
import { commonStrings } from '../strings/pt-br';
import type { ManualFeedResult } from './useManualFeed';

/** Mensagem e cor do toast para o resultado de um pedido de alimentação (spec 004). */
export function manualFeedToast(
  result: ManualFeedResult,
  deviceName: string,
): { message: string; options: ShowToastOptions } {
  return result.status === 'sent'
    ? { message: commonStrings.feed.sent(deviceName), options: { variant: 'success' } }
    : { message: result.message, options: { variant: 'warning' } };
}
