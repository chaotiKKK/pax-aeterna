"""Evaluate the authored material graph without launching or mutating Unreal."""
import math
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch


class Node:
    def __init__(self, kind, **fields):
        self.kind, self.fields, self.inputs = kind, fields, {}

    def set_editor_property(self, key, value):
        self.fields[key] = value

    def get_editor_property(self, key):
        return self.fields[key]


def multiply(a, b):
    if isinstance(a, tuple):
        return tuple(multiply(x, y) for x, y in zip(a, b)) if isinstance(b, tuple) else tuple(x*b for x in a)
    return multiply(b, a) if isinstance(b, tuple) else a*b


class Graph:
    def __init__(self):
        self.outputs = {}
        self.nodes = []

    def create(self, _material, kind, _x, _y):
        node = Node(kind)
        self.nodes.append(node)
        return node

    def connect(self, source, _output, target, port):
        target.inputs[port] = source
        return True

    def output(self, source, _output, prop):
        self.outputs[prop] = source
        return True

    def sample(self, uv, fade=1.):
        def read(node):
            def port(name, fallback=0.):
                return read(node.inputs[name]) if name in node.inputs else node.fields.get('const_'+name.lower(), fallback)
            kind, fields = node.kind, node.fields
            if kind == 'TextureCoordinate': return uv
            if kind == 'Constant2Vector': return fields['r'], fields['g']
            if kind == 'ScalarParameter': return fields['default_value']
            if kind == 'VectorParameter': return fields['default_value']
            if kind == 'Distance': return math.dist(port('A'), port('B'))
            if kind == 'Subtract': return port('A')-port('B')
            if kind == 'Abs': return abs(port(''))
            if kind == 'Divide': return port('A')/port('B')
            if kind == 'Multiply': return multiply(port('A'), port('B'))
            if kind == 'OneMinus': return 1.-port('')
            if kind == 'Saturate': return max(0., min(1., port('')))
            if kind == 'PerInstanceCustomData3Vector': return (1., 1., 1., 1.)
            if kind == 'PerInstanceCustomData': return fade
            raise AssertionError('Unsupported authored material expression: '+kind)
        return read(self.outputs['emissive'])


def authored_graph():
    graph = Graph()
    material = Node('Material')
    library = SimpleNamespace(delete_asset=lambda *_: None, set_metadata_tag=lambda *_: None,
                              save_loaded_asset=lambda *_: None)
    editing = SimpleNamespace(create_material_expression=graph.create,
                              connect_material_expressions=graph.connect,
                              connect_material_property=graph.output,
                              recompile_material=lambda *_: None,
                              delete_all_material_expressions=lambda *_: None)
    unreal = SimpleNamespace(EditorAssetLibrary=library, MaterialEditingLibrary=editing,
        load_asset=lambda *_: None,
        AssetToolsHelpers=SimpleNamespace(get_asset_tools=lambda: SimpleNamespace(create_asset=lambda *_: material)),
        Material='Material', MaterialFactoryNew=lambda: None,
        MaterialShadingModel=SimpleNamespace(MSM_UNLIT='unlit'), BlendMode=SimpleNamespace(BLEND_ADDITIVE='additive'),
        MaterialProperty=SimpleNamespace(MP_EMISSIVE_COLOR='emissive', MP_OPACITY='opacity'),
        LinearColor=lambda *values: values, log=lambda *_: None)
    for kind in ('TextureCoordinate', 'Constant2Vector', 'Distance', 'Subtract', 'Abs', 'Divide',
                 'Multiply', 'OneMinus', 'Saturate', 'VectorParameter', 'ScalarParameter',
                 'PerInstanceCustomData3Vector', 'PerInstanceCustomData'):
        setattr(unreal, 'MaterialExpression'+kind, kind)
    script = Path(__file__).resolve().parents[1]/'unreal/Import/pax_ripple_ring_material.py'
    with patch.dict(sys.modules, {'unreal': unreal}):
        runpy.run_path(str(script), run_name='__material_graph_test__')
    return graph


class RippleMaterialFootprint(unittest.TestCase):
    def test_entire_sprite_boundary_is_transparent(self):
        graph = authored_graph()
        for index in range(101):
            v = index/100.
            for uv in ((0., v), (1., v), (v, 0.), (v, 1.)):
                with self.subTest(uv=uv):
                    self.assertLessEqual(max(graph.sample(uv)), 1e-6,
                        'The soft ring tail must reach zero before the quad edge')

    def test_wreck_centre_stays_clear(self):
        graph = authored_graph()
        for uv in ((.5, .5), (.4, .5), (.6, .5), (.5, .4), (.5, .6)):
            self.assertEqual(max(graph.sample(uv)), 0.)

    def test_ring_is_visible_with_restrained_gain_and_fades_to_zero(self):
        graph = authored_graph()
        peak_uv = max(((i/1000., .5) for i in range(1001)), key=lambda uv: max(graph.sample(uv)))
        peak = max(graph.sample(peak_uv))
        self.assertGreater(peak, .2, 'A hollow centre must not be achieved by hiding the entire front')
        self.assertLessEqual(peak, 1.8, 'Emissive gain must leave room for weapon flashes and wrecks')
        self.assertAlmostEqual(max(graph.sample(peak_uv, fade=.5)), peak*.5, places=5)
        self.assertEqual(max(graph.sample(peak_uv, fade=0.)), 0.)


if __name__ == '__main__':
    unittest.main()
