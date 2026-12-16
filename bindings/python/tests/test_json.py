"""The strict JSON reader and writer."""

import unittest

from argand import NativeError
from argand.strict_json import (Document, JsonError, JsonLimits, JsonWriter, base64_decode, decimal, dumps,
                                  number_format, parse)


class JsonTests(unittest.TestCase):
    def test_parse_walks_and_compares(self):
        text = '{"a":[1,2.5,true,null],"b":"\\u00e9\\ud83d\\ude00","c":{"d":-3e2}}'
        self.assertEqual(parse(text), {"a": [1.0, 2.5, True, None], "b": "é😀", "c": {"d": -300.0}})
        with Document(text) as document, Document('{"c":{"d":-300},"b":"é😀","a":[1,2.5,true,null]}') as other:
            self.assertTrue(document.equals(other))
            self.assertEqual(document.span(document.field(0, "b")), b'"\\u00e9\\ud83d\\ude00"')
            self.assertIsNone(document.field(0, "missing"))
            self.assertGreater(len(document), 8)
        with self.assertRaises(ReferenceError):
            document.value()

    def test_strictness_and_limits(self):
        for bad in ('{"a":1,"a":2}', "[1,]", '"\x01"', "1e400", '"\\ud800"', "[01]"):
            with self.subTest(bad=bad), self.assertRaises((JsonError, NativeError)):
                parse(bad)
        with self.assertRaises(JsonError) as caught:
            parse('{"a" 1}')
        self.assertEqual(caught.exception.offset, 6)
        with self.assertRaises(JsonError):
            parse("[[[1]]]", JsonLimits(depth=2))

    def test_numbers_base64_and_writer(self):
        self.assertEqual(decimal("0.1"), 0.1)
        self.assertEqual(number_format(0.5), "0.5")
        self.assertEqual(number_format(3.0), "3")
        self.assertEqual(base64_decode("aGk="), b"hi")
        with self.assertRaises(NativeError):
            base64_decode("aGk")
        self.assertEqual(dumps({"x": [1, 2.5, "t", True, None]}), b'{"x":[1,2.5,"t",true,null]}')
        with JsonWriter() as writer:
            writer.begin("[")
            writer.integer(1)
            writer.raw('{"k":1}')
            writer.end()
            self.assertEqual(writer.bytes(), b'[1,{"k":1}]')
            writer.reset()
            self.assertEqual(writer.bytes(), b"")
