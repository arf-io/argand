"""3D graph layout, after tests/consumer/graph_spatial.c."""

import unittest
from dataclasses import replace

from argand import NativeError, available_components

if "spatial" not in available_components():
    raise unittest.SkipTest("spatial omitted from this wheel")

from argand.graph3d import (GraphEdge, GraphNode, LayoutAxis, LayoutKind, LayoutMode, LayoutOptions,
                              PackedControls, layout)
from argand.numeric import Math, MathSource


class GraphLayoutTests(unittest.TestCase):
    def test_packed_chain_axis_flat_and_groups(self):
        nodes = [GraphNode(2), GraphNode(1)]
        edges = [GraphEdge(1, 2)]
        placed, summary = layout(nodes, edges)
        self.assertEqual((placed[0].id, placed[1].id), (2, 1))
        self.assertEqual((placed[1].position, placed[0].position), ((0, 10, 2), (0, -10, -2)))
        self.assertEqual((placed[1].rank, placed[0].rank, summary.ranks, summary.components), (0, 1, 2, 1))
        self.assertEqual((summary.groups, summary.cycle_nodes), (2, 0))
        across, _ = layout(nodes, edges, LayoutOptions(axis=LayoutAxis.ACROSS))
        self.assertEqual(across[1].position, (-10, 0, 2))
        flat, _ = layout(nodes, edges, LayoutOptions(flat=True))
        self.assertEqual((flat[0].position[2], flat[1].position[2]), (0, 0))

        nodes = [GraphNode(1), GraphNode(2), GraphNode(3), GraphNode(10)]
        edges = [GraphEdge(1, 2), GraphEdge(2, 1), GraphEdge(2, 3), GraphEdge(10, 10)]
        placed, summary = layout(nodes, edges)
        self.assertEqual((placed[0].rank, placed[1].rank, placed[2].rank), (0, 0, 1))
        self.assertTrue(placed[0].group == placed[1].group != placed[2].group)
        self.assertEqual((summary.cycle_nodes, summary.components), (3, 2))
        self.assertTrue(placed[3].component != placed[0].component and placed[3].position[0] > placed[2].position[0])

    def test_force_is_deterministic_independent_of_input_order_and_seeded(self):
        nodes = [GraphNode(1), GraphNode(2), GraphNode(3), GraphNode(12)]
        edges = [GraphEdge(1, 2), GraphEdge(1, 3, 2), GraphEdge(3, 12)]
        force = LayoutOptions(mode=LayoutMode.FORCE, packed=PackedControls(seed=77))
        first, _ = layout(nodes, edges, force)
        self.assertEqual(layout(nodes, edges, force)[0], first)
        reversed_placed, _ = layout(nodes[::-1], edges, force)
        self.assertEqual({p.id: p.position for p in reversed_placed}, {p.id: p.position for p in first})
        other, _ = layout(nodes, edges, replace(force, packed=PackedControls(seed=78)))
        self.assertNotEqual(other[0].position, first[0].position)
        bundled, _ = layout(nodes, edges, replace(force, math=Math(MathSource.BUNDLED)))
        self.assertEqual(len(bundled), 4)

    def test_pinned_grid_and_refusals(self):
        nodes = [GraphNode(1, pinned=True, position=(3, 4, 5)), GraphNode(2)]
        for mode in LayoutMode:
            placed, _ = layout(nodes, [GraphEdge(1, 2)], LayoutOptions(kind=LayoutKind.GRID, mode=mode))
            self.assertEqual(placed[0].position, (3, 4, 5))
        for bad in ([GraphNode(0)], [GraphNode(1), GraphNode(1)]):
            with self.assertRaises(NativeError):
                layout(bad)
        with self.assertRaises(NativeError):
            layout([GraphNode(1)], [GraphEdge(1, 9)])
        with self.assertRaises(ValueError):
            layout([GraphNode(i + 1) for i in range(600)])
        placed, _ = layout([GraphNode(i + 1) for i in range(600)], options=LayoutOptions(max_nodes=600))
        self.assertEqual(len(placed), 600)
        with self.assertRaises(ValueError):
            layout([GraphNode(i + 1) for i in range(3)], options=LayoutOptions(max_nodes=2))
