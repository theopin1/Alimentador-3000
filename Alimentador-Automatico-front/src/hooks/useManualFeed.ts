import { useCallback, useState } from 'react';
import { feedingService } from '../services/feeding.service';
import type { ApiErrorPayload } from '../services/api';
import type { FeedingEvent, ID, ManualFeedPayload } from '../services/types';
import { commonStrings } from '../strings/pt-br';

function isApiErrorPayload(value: unknown): value is ApiErrorPayload {
  return (
    typeof value === 'object' &&
    value !== null &&
    'status' in value &&
    'message' in value
  );
}

/**
 * Resultado de um pedido de alimentação manual (spec 004).
 * - `sent`: a API aceitou e o alimentador vai executar.
 * - `alreadyPending`: já havia um pedido aguardando o alimentador (HTTP 409).
 */
export type ManualFeedResult =
  | { status: 'sent'; event: FeedingEvent }
  | { status: 'alreadyPending'; message: string };

export interface UseManualFeedResult {
  feed: (deviceId: ID, payload?: ManualFeedPayload) => Promise<ManualFeedResult>;
  isFeeding: boolean;
}

export function useManualFeed(): UseManualFeedResult {
  const [isFeeding, setIsFeeding] = useState(false);

  const feed = useCallback(
    async (deviceId: ID, payload: ManualFeedPayload = {}): Promise<ManualFeedResult> => {
      setIsFeeding(true);
      try {
        const event = await feedingService.triggerManualFeed(deviceId, payload);
        return { status: 'sent', event };
      } catch (error) {
        if (isApiErrorPayload(error) && error.status === 409) {
          return { status: 'alreadyPending', message: error.message };
        }
        const message = isApiErrorPayload(error) ? error.message : commonStrings.feed.error;
        throw new Error(message, { cause: error });
      } finally {
        setIsFeeding(false);
      }
    },
    [],
  );

  return { feed, isFeeding };
}

export default useManualFeed;
