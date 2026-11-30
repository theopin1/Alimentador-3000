import { useState } from 'react';

/**
 * Quantas vezes o modal já foi aberto (spec 010).
 *
 * Usado como `key` do conteúdo de um modal: cada abertura monta o formulário de novo,
 * com o estado inicial vindo das props, sem `useEffect` copiando props para o estado.
 * O conteúdo continua montado depois de fechar, para não sumir durante o fade-out do Modal.
 *
 * O contador é atualizado durante o render, quando `isOpen` passa de falso para verdadeiro
 * (o padrão "guardar informação de renders anteriores" da documentação do React).
 */
export function useOpenCount(isOpen: boolean): number {
  const [state, setState] = useState({ wasOpen: isOpen, count: 0 });

  if (isOpen !== state.wasOpen) {
    const count = isOpen ? state.count + 1 : state.count;
    setState({ wasOpen: isOpen, count });
    return count;
  }

  return state.count;
}

export default useOpenCount;
