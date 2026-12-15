"""Authors MobSky's weather assets: the rain sprite materials and NS_MobRain.

Run from the Sky menu's Generate Materials, or by hand with MobSky/Python, MobLights/Python and the vfx skill's
scripts on sys.path:

    import importlib, author_weather
    importlib.reload(author_weather)
    author_weather.build_rain_materials()

The materials are unlit and lit by the sky instead: the fog collection's ambient tints them, so rain at night
is blue and dim rather than glowing white.
"""

import unreal

from author_lights import MEL, MP, CMOT, _tools, _clear_material, _existing, _expr, _spread, custom, link
from author_fog import _mask, _collection_param, COLLECTION_PATH as FOG_COLLECTION_PATH

ROOT = '/MobSky/Weather'

_STREAK = """
const float Across = abs(UV.x * 2.0f - 1.0f);
const float Along = sin(3.14159f * saturate(UV.y));
const float A = (1.0f - Across * Across) * Along * TintA;
return float4(Tint.rgb * (Ambient * 3.0f + 0.15f), A);
"""

_SPLASH = """
const float R = length(UV * 2.0f - 1.0f);
const float Rim = smoothstep(0.5f, 0.85f, R) * (1.0f - smoothstep(0.85f, 1.0f, R));
const float Fill = (1.0f - smoothstep(0.0f, 0.85f, R)) * 0.25f;
return float4(Tint.rgb * (Ambient * 3.0f + 0.15f), (Rim + Fill) * TintA);
"""

# A veil, streaked along its height the way a gust drives rain in sheets.
_SHEET = """
const float2 P = UV * 2.0f - 1.0f;
const float Body = saturate(1.0f - dot(P, P));
const float Streak = 0.6f + 0.4f * sin(UV.x * 37.0f + sin(UV.y * 5.0f) * 2.0f);
return float4(Tint.rgb * (Ambient * 2.0f + 0.08f), Body * Body * Streak * TintA);
"""


def _log(msg):
    unreal.log('[MobSky weather] ' + str(msg))


def _material(name, code, description):
    path = ROOT + '/' + name
    mat = _existing(path)
    if mat is not None:
        _clear_material(mat)
    else:
        mat = _tools().create_asset(name, ROOT, unreal.Material, unreal.MaterialFactoryNew())

    mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_SURFACE)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('used_with_niagara_sprites', True)
    mat.set_editor_property('use_translucency_vertex_fog', False)

    uv = _expr(mat, unreal.MaterialExpressionTextureCoordinate, 0, 0)
    tint = _expr(mat, unreal.MaterialExpressionParticleColor, 0, 120)
    fog = unreal.load_asset(FOG_COLLECTION_PATH)
    ambient = _mask(mat, _collection_param(mat, fog, 'AmbientColor', 0, 240), 'rgb', 100, 240)

    node = custom(mat, code, CMOT.CMOT_FLOAT4, ['UV', 'Tint', 'TintA', 'Ambient'], [], 400, 0, description)
    node.set_editor_property('include_file_paths', [])
    link(uv, '', node, 'UV')
    # The particle colour's default output is RGB only; alpha comes on its own pin.
    link(tint, '', node, 'Tint')
    link(tint, 'A', node, 'TintA')
    link(ambient, '', node, 'Ambient')

    MEL.connect_material_property(_mask(mat, node, 'rgb', 600, 0), '', MP.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(_mask(mat, node, 'a', 600, 120), '', MP.MP_OPACITY)

    _spread(MEL.get_material_expressions(mat))
    MEL.recompile_material(mat)
    if not unreal.EditorLoadingAndSavingUtils.save_packages([mat.get_outermost()], False):
        raise RuntimeError('could not save ' + mat.get_path_name())
    _log('%s: %d nodes' % (name, len(MEL.get_material_expressions(mat))))
    return mat


def build_rain_materials():
    return [
        _material('M_MobRainStreak', _STREAK, 'A raindrop streak: soft across, tapered at both ends.'),
        _material('M_MobRainSplash', _SPLASH, 'A splash crown on the ground: a bright rim round a faint fill.'),
        _material('M_MobRainSheet', _SHEET, 'A sheet of rain driven by the wind: a soft veil streaked along its height.'),
    ]
