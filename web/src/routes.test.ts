import { describe, expect, it } from 'vitest'

import { interpretarRotaExperimento, urlDetalheExperimento, urlListaExperimentos } from './routes'

describe('URLs de experimentos', () => {
  it('usa a raiz como página de experimentos', () => {
    expect(
      urlListaExperimentos({ kind: 'list', search: '', source: 'all', order: 'recent', page: 1 }),
    ).toBe('/')
  })

  it('preserva filtros, ordem e página na URL da listagem', () => {
    const route = {
      kind: 'list' as const,
      search: 'motor cc',
      source: 'published' as const,
      order: 'oldest' as const,
      page: 3,
    }
    const url = urlListaExperimentos(route)
    expect(url).toContain('/?busca=motor+cc&origem=publicados&ordem=antigos&pagina=3')
    expect(interpretarRotaExperimento(url)).toEqual(route)
  })

  it('abre um ID e a etapa diretamente sem depender de memória da interface', () => {
    const back = urlListaExperimentos({
      kind: 'list',
      search: 'teste',
      source: 'all',
      order: 'recent',
      page: 2,
    })
    expect(
      interpretarRotaExperimento(urlDetalheExperimento('local', 'abc-123', '03', back)),
    ).toEqual({ kind: 'detail', source: 'local', id: 'abc-123', stage: '03', returnTo: back })
  })

  it('não trata caminhos desconhecidos como a listagem', () => {
    expect(interpretarRotaExperimento('/pagina-inexistente')).toEqual({ kind: 'not-found' })
  })

  it('ignora etapa e retorno inválidos', () => {
    expect(
      interpretarRotaExperimento(
        '/experimentos/publicados/id?etapa=99&voltar=https%3A%2F%2Fexample.com',
      ),
    ).toEqual({ kind: 'detail', source: 'published', id: 'id', stage: '01', returnTo: undefined })
  })
})
