import { useState, type FormEvent } from 'react';
import { Button, Modal, TextField } from './ui';
import { useOpenCount } from '../hooks/useOpenCount';
import { commonStrings } from '../strings/pt-br';

const MANUAL_FEED_MIN_GRAMS = 10;
const MANUAL_FEED_MAX_GRAMS = 500;
const MANUAL_FEED_PRESETS = [10, 20, 30, 50] as const;
const MANUAL_FEED_DEFAULT_GRAMS = MANUAL_FEED_PRESETS[0];

interface ManualFeedDialogProps {
  isOpen: boolean;
  onClose: () => void;
  onConfirm: (grams: number) => void;
  deviceName: string;
  isLoading?: boolean;
}

/** Liberação manual com escolha da quantidade (a API aceita de 10 a 500 g). */
export function ManualFeedDialog({
  isOpen,
  onClose,
  onConfirm,
  deviceName,
  isLoading = false,
}: ManualFeedDialogProps) {
  // Spec 010: o formulário volta ao padrão a cada abertura (key), sem efeito de reset.
  const openCount = useOpenCount(isOpen);

  return (
    <Modal
      isOpen={isOpen}
      onClose={onClose}
      title={commonStrings.feed.confirmTitle}
      description={commonStrings.feed.confirmDescription(deviceName)}
    >
      <ManualFeedForm
        key={openCount}
        onCancel={onClose}
        onConfirm={onConfirm}
        isLoading={isLoading}
      />
    </Modal>
  );
}

interface ManualFeedFormProps {
  onCancel: () => void;
  onConfirm: (grams: number) => void;
  isLoading: boolean;
}

function ManualFeedForm({ onCancel, onConfirm, isLoading }: ManualFeedFormProps) {
  const [grams, setGrams] = useState(String(MANUAL_FEED_DEFAULT_GRAMS));
  const [error, setError] = useState<string | null>(null);

  function handleSubmit(event: FormEvent<HTMLFormElement>) {
    event.preventDefault();
    const value = Number(grams);
    if (
      !Number.isInteger(value) ||
      value < MANUAL_FEED_MIN_GRAMS ||
      value > MANUAL_FEED_MAX_GRAMS
    ) {
      setError(
        commonStrings.feed.invalidAmount(MANUAL_FEED_MIN_GRAMS, MANUAL_FEED_MAX_GRAMS),
      );
      return;
    }
    setError(null);
    onConfirm(value);
  }

  return (
    <form onSubmit={handleSubmit} className="flex flex-col gap-4" noValidate>
      <div
        role="group"
        aria-label={commonStrings.feed.presetsLabel}
        className="grid grid-cols-4 gap-2"
      >
        {MANUAL_FEED_PRESETS.map((preset) => {
          const selected = Number(grams) === preset;
          return (
            <button
              key={preset}
              type="button"
              aria-pressed={selected}
              onClick={() => {
                setGrams(String(preset));
                setError(null);
              }}
              disabled={isLoading}
              className={`rounded-md border px-2 py-2 text-sm font-semibold transition-colors focus:outline-none focus-visible:ring-2 focus-visible:ring-emerald-400 ${
                selected
                  ? 'border-emerald-500 bg-emerald-50 text-emerald-700'
                  : 'border-zinc-200 bg-white text-zinc-700 hover:bg-zinc-50'
              }`}
            >
              {commonStrings.feed.grams(preset)}
            </button>
          );
        })}
      </div>

      <TextField
        label={commonStrings.feed.amountLabel}
        type="number"
        inputMode="numeric"
        min={MANUAL_FEED_MIN_GRAMS}
        max={MANUAL_FEED_MAX_GRAMS}
        step={1}
        value={grams}
        onChange={(event) => {
          setGrams(event.target.value);
          setError(null);
        }}
        error={error ?? undefined}
        disabled={isLoading}
      />

      <p className="text-xs text-zinc-500">{commonStrings.feed.approxNote}</p>

      <div className="flex gap-3">
        <Button
          type="button"
          variant="secondary"
          className="flex-1"
          onClick={onCancel}
          disabled={isLoading}
        >
          {commonStrings.cancel}
        </Button>
        <button
          type="submit"
          disabled={isLoading}
          className="inline-flex flex-1 items-center justify-center gap-2 rounded-md bg-zinc-700 px-4 py-3 text-sm font-semibold text-white transition-colors hover:bg-zinc-800 active:bg-zinc-900 focus:outline-none focus-visible:ring-2 focus-visible:ring-offset-2 disabled:cursor-not-allowed disabled:bg-zinc-400"
        >
          {isLoading ? commonStrings.loading : commonStrings.feed.confirmLabel}
        </button>
      </div>
    </form>
  );
}

export default ManualFeedDialog;
