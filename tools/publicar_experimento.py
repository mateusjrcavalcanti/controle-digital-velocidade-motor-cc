#!/usr/bin/env python3
"""Inclui um ensaio exportado no arquivo único data/publicados.json, sem fazer push.

Uso: python3 tools/publicar_experimento.py sessao.json --title 'Ensaio 1'
Revise data/publicados.json antes de fazer commit e push.
"""
import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PUBLIC = ROOT / 'data' / 'publicados.json'


def numbers(value: object, fields: tuple[str, ...]) -> dict | None:
    if not isinstance(value, dict):
        return None
    return {key: value[key] for key in fields if key in value and
            ((isinstance(value[key], (int, float)) and not isinstance(value[key], bool)) or
             (key.endswith('_id') and isinstance(value[key], str)))}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--title', required=True)
    args = parser.parse_args()
    source = json.loads(args.source.read_text(encoding='utf-8'))
    if not isinstance(source, dict) or not isinstance(source.get('events'), list):
        parser.error('Arquivo exportado sem lista de eventos.')
    if source.get('origin') not in ('MEDIDO', 'SIMULADO') or not isinstance(source.get('startedAt'), str):
        parser.error('Origem ou data inválida.')
    ident = str(source.get('id', ''))
    if not re.fullmatch(r'[a-zA-Z0-9-]{8,80}', ident):
        parser.error('Identificador inválido.')
    if not 3 <= len(args.title.strip()) <= 100:
        parser.error('Título deve ter entre 3 e 100 caracteres.')
    document = json.loads(PUBLIC.read_text(encoding='utf-8'))
    if any(item.get('id') == ident for item in document['experiments']):
        parser.error('Este ensaio já foi publicado; não sobrescreva dados.')
    telemetry = []
    for event in source['events']:
        if not isinstance(event, dict) or event.get('direction') != 'rx':
            continue
        frame = event.get('frame')
        if not isinstance(frame, dict) or frame.get('type') != 'TELEMETRY' or frame.get('v') != 1:
            continue
        fields = ('v', 'type', 'session_id', 'seq', 't_us', 'state', 'mode', 'r_rpm', 'rpm_filtered', 'duty_applied', 'error', 'dropped')
        telemetry.append({'at': str(event.get('at', '')), 'direction': 'rx',
                          'frame': {key: frame[key] for key in fields if key in frame}})
    if source['origin'] == 'MEDIDO' and not telemetry:
        parser.error('Ensaio MEDIDO sem telemetria; publicação recusada.')
    experiment = {
        'id': ident,
        'startedAt': source['startedAt'],
        'endedAt': source.get('endedAt') if isinstance(source.get('endedAt'), str) else None,
        'state': source.get('state') if source.get('state') in ('concluída', 'interrompida') else 'concluída',
        'origin': source['origin'],
        'board': 'WeAct STM32H723VGT6 · PICDEM DM163029',
        'model': numbers(source.get('model'), ('model_id', 'k', 'tau', 'theta', 'rmse', 'mae', 'bias')),
        'design': numbers(source.get('design'), ('design_id', 'model_id', 'candidate_index', 'kc', 'kp', 'ki', 'kd', 'tf')),
        'simulation': numbers(source.get('simulation'), ('points', 'overshoot_pct', 'settling_s', 'iae', 'ise')),
        'tustin': numbers(source.get('tustin'), ('design_id', 'ts_s', 'a1', 'a2', 'b0', 'b1', 'b2')),
        'events': telemetry,
    }
    document['experiments'].append({'id': ident, 'title': args.title.strip(),
                                    'startedAt': experiment['startedAt'], 'origin': experiment['origin'],
                                    'experiment': experiment})
    document['experiments'].sort(key=lambda item: item['startedAt'], reverse=True)
    PUBLIC.write_text(json.dumps(document, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(f'Experimento incluído em {PUBLIC}. Revise antes de fazer commit/push.')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
