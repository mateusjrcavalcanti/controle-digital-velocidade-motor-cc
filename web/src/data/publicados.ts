import { ehExperimento, type Experiment } from '@/data/experimentos-locais'

export interface EntradaPublicada {
  id: string
  title: string
  startedAt: string
  origin: 'MEDIDO' | 'SIMULADO'
  decision?: 'test_again' | 'accept' | 'stop'
  summary?: string
}

interface DocumentoPublicado {
  version: 1
  experiments: Array<EntradaPublicada & { experiment: Experiment }>
}

async function carregarDocumento(): Promise<DocumentoPublicado> {
  const response = await fetch(`${import.meta.env.BASE_URL}experimentos.json`, {
    cache: 'no-cache',
  })
  if (!response.ok) throw new Error('Histórico publicado indisponível.')
  const documento: unknown = await response.json()
  if (
    !documento ||
    typeof documento !== 'object' ||
    !('experiments' in documento) ||
    !Array.isArray(documento.experiments)
  ) {
    throw new Error('Arquivo de experimentos publicados inválido.')
  }
  return documento as DocumentoPublicado
}

export async function carregarIndicePublicado(): Promise<EntradaPublicada[]> {
  const documento = await carregarDocumento()
  return documento.experiments
    .filter(
      (item) =>
        typeof item.id === 'string' &&
        typeof item.title === 'string' &&
        typeof item.startedAt === 'string' &&
        (item.origin === 'MEDIDO' || item.origin === 'SIMULADO'),
    )
    .map(({ id, title, startedAt, origin, decision, summary }) => ({
      id,
      title,
      startedAt,
      origin,
      decision,
      summary,
    }))
}

export async function carregarExperimentoPublicado(entry: EntradaPublicada): Promise<Experiment> {
  const documento = await carregarDocumento()
  const encontrado = documento.experiments.find((item) => item.id === entry.id)
  if (!encontrado || !ehExperimento(encontrado.experiment))
    throw new Error('Experimento publicado não encontrado ou inválido.')
  return encontrado.experiment
}
