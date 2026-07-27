"""
Python port of the Rocket++ / NovADE DSL compiler.

Faithful (bugs-and-all) translation of:
  - Utils.h          -> read_file_to_string()
  - SyntaxData.h     -> constants / enums / Token / VariableDeclaration
  - core_parser.cpp  -> Parser class (Tokenize, Parse, semantic_analysis, transpiler, Compile)

Purpose: benchmark comparison against the C++ original. Behavior (including
the couple of odd/buggy control-flow bits in the original, noted inline) is
preserved deliberately rather than "fixed", so the comparison is apples-to-apples.
"""

import math
import sys
import time
from dataclasses import dataclass
from enum import Enum, auto
from typing import Dict, List, Optional, Set, Tuple


# ============================================================
# Utils.h
# ============================================================

def read_file_to_string(file_path: str) -> str:
    try:
        with open(file_path, "r") as f:
            return f.read()
    except OSError as exc:
        raise RuntimeError(f"Could not open file: {file_path}") from exc


# ============================================================
# SyntaxData.h
# ============================================================

K_LAYER_THICKNESS = 1e-6  # Resolution detail for nose cone, 0.1mm.

LENGTH_UNITS: Dict[str, float] = {"mm": 1e-3, "cm": 1e-2, "m": 1.0, "km": 1e3}
MASS_UNITS: Dict[str, float] = {"g": 1e-3, "kg": 1.0, "t": 1e3}
FORCE_UNITS: Dict[str, float] = {"N": 1.0, "kN": 1e3}
TIME_UNITS: Dict[str, float] = {"s": 1.0, "min": 60.0, "h": 3600.0}
DENSITY_UNITS: Dict[str, float] = {"kg/m^3": 1.0, "g/cm^3": 1000.0, "g/cc": 1000.0}
IMPULSE_UNITS: Dict[str, float] = {"Ns": 1.0, "kNs": 1e3}


class TokenKind(Enum):
    IDENTIFIER = auto()
    NUMBER = auto()
    LENGTH_UNIT = auto()
    MASS_UNIT = auto()
    FORCE_UNIT = auto()
    TIME_UNIT = auto()
    DENSITY_UNIT = auto()
    IMPULSE_UNIT = auto()
    STRING = auto()
    COLON = auto()
    COMMA = auto()
    NEWLINE = auto()
    LBRACE = auto()
    RBRACE = auto()
    LBRACKET = auto()
    RBRACKET = auto()
    EOF = auto()
    INVALID = auto()


_UNIT_KINDS = (
    TokenKind.LENGTH_UNIT,
    TokenKind.MASS_UNIT,
    TokenKind.FORCE_UNIT,
    TokenKind.TIME_UNIT,
    TokenKind.DENSITY_UNIT,
    TokenKind.IMPULSE_UNIT,
)


@dataclass
class Token:
    kind: TokenKind
    value: str
    line: int


def classify_unit(unit: str, line: int) -> Token:
    if unit in LENGTH_UNITS:
        return Token(TokenKind.LENGTH_UNIT, unit, line)
    elif unit in MASS_UNITS:
        return Token(TokenKind.MASS_UNIT, unit, line)
    elif unit in FORCE_UNITS:
        return Token(TokenKind.FORCE_UNIT, unit, line)
    elif unit in TIME_UNITS:
        return Token(TokenKind.TIME_UNIT, unit, line)
    elif unit in DENSITY_UNITS:
        return Token(TokenKind.DENSITY_UNIT, unit, line)
    elif unit in IMPULSE_UNITS:
        return Token(TokenKind.IMPULSE_UNIT, unit, line)
    else:
        return Token(TokenKind.INVALID, unit, line)


def token_kind_name(kind: TokenKind) -> str:
    return {
        TokenKind.IDENTIFIER: "Identifier",
        TokenKind.NUMBER: "Number",
        TokenKind.LENGTH_UNIT: "LengthUnit",
        TokenKind.MASS_UNIT: "MassUnit",
        TokenKind.FORCE_UNIT: "ForceUnit",
        TokenKind.TIME_UNIT: "TimeUnit",
        TokenKind.DENSITY_UNIT: "DensityUnit",
        TokenKind.IMPULSE_UNIT: "ImpulseUnit",
        TokenKind.STRING: "String",
        TokenKind.COLON: "Colon",
        TokenKind.COMMA: "Comma",
        TokenKind.NEWLINE: "Newline",
        TokenKind.LBRACE: "LBrace",
        TokenKind.RBRACE: "RBrace",
        TokenKind.LBRACKET: "LBracket",
        TokenKind.RBRACKET: "RBracket",
        TokenKind.EOF: "Eof",
        TokenKind.INVALID: "Invalid",
    }.get(kind, "Unknown")


K_BUILTIN_STRUCTS: List[str] = [
    "Cylinder", "Circle", "Rectangle", "Square",
    "Sphere", "Cone", "Trapezoid", "Compound",
]


class TypeName(Enum):
    UNKNOWN = auto()
    NUMBER = auto()
    LENGTH = auto()
    MASS = auto()
    FORCE = auto()
    TIME = auto()
    DENSITY = auto()
    IMPULSE = auto()
    STRING = auto()


@dataclass
class VariableDeclaration:
    name: str
    value: str
    type: TypeName


def var_type_to_string(t: TypeName) -> str:
    return {
        TypeName.STRING: "String",
        TypeName.NUMBER: "Number",
        TypeName.LENGTH: "Length",
        TypeName.MASS: "Mass",
        TypeName.FORCE: "Force",
        TypeName.TIME: "Time",
        TypeName.DENSITY: "Density",
        TypeName.IMPULSE: "Impulse",
        TypeName.UNKNOWN: "Unknown",
    }.get(t, "Unknown")


SYMBOLS_NEEDED: List[Tuple[str, TypeName]] = [
    ("Rocket/NoseCone/Type", TypeName.STRING),
    ("Rocket/NoseCone/Diameter", TypeName.LENGTH),
    ("Rocket/NoseCone/Length", TypeName.LENGTH),
    ("Rocket/NoseCone/Material", TypeName.DENSITY),
    ("Rocket/NoseCone/Thickness", TypeName.LENGTH),

    ("Rocket/BodyTube/Diameter", TypeName.LENGTH),
    ("Rocket/BodyTube/Length", TypeName.LENGTH),
    ("Rocket/BodyTube/Material", TypeName.DENSITY),
    ("Rocket/BodyTube/Thickness", TypeName.LENGTH),

    ("Rocket/Fins/Count", TypeName.NUMBER),
    ("Rocket/Fins/Material", TypeName.DENSITY),
    ("Rocket/Fins/Thickness", TypeName.LENGTH),
    ("Rocket/Fins/Position_From_Bottom", TypeName.LENGTH),

    ("Rocket/Motor/Name", TypeName.STRING),
    ("Rocket/Motor/TotalImpulse", TypeName.IMPULSE),
    ("Rocket/Motor/BurnTime", TypeName.TIME),
    ("Rocket/Motor/MassWithFuel", TypeName.MASS),
    ("Rocket/Motor/DryMass", TypeName.MASS),
    ("Rocket/Motor/Position_From_Bottom", TypeName.LENGTH),
]


# ============================================================
# core_parser.cpp  (anonymous-namespace helpers)
# ============================================================

def _commas_to_newlines(source: str) -> str:
    chars = list(source)
    in_string = False
    for i, c in enumerate(chars):
        if c == '"':
            in_string = not in_string
        elif c == ',' and not in_string:
            chars[i] = '\n'
    return "".join(chars)


def _flush_buffer(buf: str, tokens: List[Token], line: int) -> str:
    """Mirrors FlushBuffer(std::string&, ...). Returns the new (cleared) buffer
    since Python strings are immutable and can't be cleared by reference."""
    if not buf:
        return buf

    ws = " \t"
    start = None
    for i, ch in enumerate(buf):
        if ch not in ws:
            start = i
            break
    if start is None:
        return ""
    end = None
    for i in range(len(buf) - 1, -1, -1):
        if buf[i] not in ws:
            end = i
            break
    trimmed = buf[start:end + 1]

    if trimmed[0].isdigit() or trimmed[0] == '-':
        i = 0
        while i < len(trimmed) and (trimmed[i].isdigit() or trimmed[i] == '.' or trimmed[i] == '-'):
            i += 1
        number = trimmed[:i]
        unit = trimmed[i:]
        tokens.append(Token(TokenKind.NUMBER, number, line))
        if unit:
            tokens.append(classify_unit(unit, line))
    else:
        tokens.append(Token(TokenKind.IDENTIFIER, trimmed, line))

    return ""


@dataclass
class Point:
    x: float
    y: float


class Parser:
    # Static/class members mirroring Parser::program_ / Parser::variables_
    program: str = ""
    variables: List[VariableDeclaration] = []

    # module-scope `tokens` in the C++ anonymous namespace
    _tokens: List[Token] = []

    # ---------------- loading ----------------

    @classmethod
    def load_program(cls, file_path: str = "test.rpp") -> None:
        cls.program = read_file_to_string(file_path)

    # ---------------- Tokenize ----------------

    @classmethod
    def tokenize(cls) -> int:
        cls.program = _commas_to_newlines(cls.program)
        in_string = False
        in_comment = False
        last_string = ""
        buf = ""
        line = 1

        for c in cls.program:
            if in_string:
                last_string += c
                if c == '"':
                    in_string = False
                    cls._tokens.append(Token(TokenKind.STRING, last_string, line))
                    last_string = ""
                continue
            if (c == '\t' or c == ' ') and not in_comment:
                continue
            elif c == '#':
                in_comment = True
            elif c == '\n':
                buf = _flush_buffer(buf, cls._tokens, line)
                if len(cls._tokens) > 1 and cls._tokens[-1].kind == TokenKind.NEWLINE:
                    continue  # prevent duplicate newlines (note: line NOT incremented here, matches original)
                cls._tokens.append(Token(TokenKind.NEWLINE, "\\n", line))
                line += 1
                in_comment = False
                continue
            elif c == '{':
                buf = _flush_buffer(buf, cls._tokens, line)
                cls._tokens.append(Token(TokenKind.LBRACE, "{", line))
                continue
            elif c == '}':
                buf = _flush_buffer(buf, cls._tokens, line)
                cls._tokens.append(Token(TokenKind.RBRACE, "}", line))
                continue
            elif c == '[':
                buf = _flush_buffer(buf, cls._tokens, line)
                cls._tokens.append(Token(TokenKind.LBRACKET, "[", line))
                continue
            elif c == ']':
                buf = _flush_buffer(buf, cls._tokens, line)
                cls._tokens.append(Token(TokenKind.RBRACKET, "]", line))
                continue
            elif c == '"':
                in_string = True
                last_string = '"'
                continue
            elif c == ':':
                buf = _flush_buffer(buf, cls._tokens, line)
                cls._tokens.append(Token(TokenKind.COLON, ":", line))
                continue

            buf += c

        _flush_buffer(buf, cls._tokens, line)
        return 0

    # ---------------- Parse ----------------

    @classmethod
    def parse(cls) -> int:
        cls._tokens.append(Token(TokenKind.EOF, "EOF", 4096))

        for t in cls._tokens:
            if t.kind == TokenKind.INVALID:
                print(f"Error: Invalid token '{t.value}' at line {t.line}", file=sys.stderr)
                return 1

        class_depth: List[str] = []
        prev_token_kind = TokenKind.NEWLINE
        last_symbol = ""
        brace_depth = 0
        list_init_brace_depth = 0
        in_list = False
        list_idx = -1
        list_root = ""

        for t in cls._tokens:
            if t.kind == TokenKind.NEWLINE:
                if in_list and (brace_depth - list_init_brace_depth) == 0:
                    list_idx += 1
                    last_symbol = list_root + "/" + str(list_idx)
                if prev_token_kind == TokenKind.NUMBER:
                    pos = last_symbol.rfind('/')
                    if pos != -1:
                        last_symbol = last_symbol[:pos]
                    else:
                        last_symbol = ""

            if t.kind == TokenKind.IDENTIFIER:
                if t.value[0] == '#':
                    continue

                if '/' in t.value:
                    print(
                        f"Error: Invalid identifier '{t.value}' at line {t.line} "
                        f"Identifier contains invalid character '/'",
                        file=sys.stderr,
                    )
                    return 1

                if prev_token_kind == TokenKind.COLON:
                    found = False
                    for macro in cls.variables:
                        if macro.name == t.value:
                            for var in cls.variables:
                                if var.name == last_symbol:
                                    var.value = macro.value
                                    var.type = macro.type
                                    found = True
                                    break
                            break
                    if not found and t.value in K_BUILTIN_STRUCTS:
                        if last_symbol:
                            last_symbol += "/" + t.value
                        else:
                            last_symbol = t.value
                        found = True

                    if not found:
                        print(f"Error: Undefined variable '{t.value}' at line {t.line}", file=sys.stderr)
                        return 1

                    pos = last_symbol.rfind('/')
                    if pos != -1:
                        last_symbol = last_symbol[:pos]
                    else:
                        last_symbol = ""
                else:
                    if last_symbol:
                        last_symbol += "/" + t.value
                    else:
                        last_symbol = t.value

            if t.kind == TokenKind.COLON:
                if prev_token_kind != TokenKind.IDENTIFIER:
                    print(f"Error: Colon ':' must follow an identifier at line {t.line}", file=sys.stderr)
                    return 1
                cls.variables.append(VariableDeclaration(last_symbol, "", TypeName.UNKNOWN))

            if t.kind == TokenKind.NUMBER:
                if prev_token_kind != TokenKind.COLON:
                    print(f"Error: Number must follow a colon ':' at line {t.line}", file=sys.stderr)
                    return 1
                for var in cls.variables:
                    if var.name == last_symbol:
                        var.value = t.value
                        var.type = TypeName.NUMBER
                        break

            if t.kind in _UNIT_KINDS:
                if prev_token_kind != TokenKind.NUMBER:
                    print(f"Error: Unit can't be standalone! {t.line}", file=sys.stderr)
                    return 1
                for var in cls.variables:
                    if var.name == last_symbol:
                        if t.kind == TokenKind.LENGTH_UNIT:
                            var.type = TypeName.LENGTH
                        elif t.kind == TokenKind.MASS_UNIT:
                            var.type = TypeName.MASS
                        elif t.kind == TokenKind.FORCE_UNIT:
                            var.type = TypeName.FORCE
                        elif t.kind == TokenKind.TIME_UNIT:
                            var.type = TypeName.TIME
                        elif t.kind == TokenKind.DENSITY_UNIT:
                            var.type = TypeName.DENSITY
                        elif t.kind == TokenKind.IMPULSE_UNIT:
                            var.type = TypeName.IMPULSE
                        else:
                            var.type = TypeName.UNKNOWN

                        if var.type == TypeName.LENGTH and t.value in LENGTH_UNITS:
                            var.value = str(float(var.value) * LENGTH_UNITS[t.value])
                        elif var.type == TypeName.MASS and t.value in MASS_UNITS:
                            var.value = str(float(var.value) * MASS_UNITS[t.value])
                        elif var.type == TypeName.FORCE and t.value in FORCE_UNITS:
                            var.value = str(float(var.value) * FORCE_UNITS[t.value])
                        elif var.type == TypeName.TIME and t.value in TIME_UNITS:
                            var.value = str(float(var.value) * TIME_UNITS[t.value])
                        elif var.type == TypeName.DENSITY and t.value in DENSITY_UNITS:
                            var.value = str(float(var.value) * DENSITY_UNITS[t.value])
                        elif var.type == TypeName.IMPULSE and t.value in IMPULSE_UNITS:
                            var.value = str(float(var.value) * IMPULSE_UNITS[t.value])
                        # NOTE: original loop has no `break` here either.

                pos = last_symbol.rfind('/')
                if pos != -1:
                    last_symbol = last_symbol[:pos]
                else:
                    last_symbol = ""

            if t.kind == TokenKind.STRING:
                if prev_token_kind != TokenKind.COLON:
                    print(f"Error: String must follow a colon ':' at line {t.line}", file=sys.stderr)
                    return 1
                for var in cls.variables:
                    if var.name == last_symbol:
                        var.value = t.value
                        var.type = TypeName.STRING
                        break
                pos = last_symbol.rfind('/')
                if pos != -1:
                    last_symbol = last_symbol[:pos]
                else:
                    last_symbol = ""

            if t.kind == TokenKind.LBRACE:
                class_depth.append(last_symbol)
                brace_depth += 1

            if t.kind == TokenKind.RBRACE:
                if brace_depth == 0:
                    print(f"Error: Unmatched closing brace '}}' at line {t.line}", file=sys.stderr)
                    return 1
                brace_depth -= 1
                last_symbol = class_depth.pop()

                tag_pos = last_symbol.rfind('/')
                last_segment = last_symbol[tag_pos + 1:] if tag_pos != -1 else last_symbol

                if last_segment in K_BUILTIN_STRUCTS:
                    if tag_pos != -1:
                        last_symbol = last_symbol[:tag_pos]
                    else:
                        last_symbol = ""

                pos = last_symbol.rfind('/')
                if pos != -1:
                    last_symbol = last_symbol[:pos]
                else:
                    last_symbol = ""

            if t.kind == TokenKind.LBRACKET:
                in_list = True
                list_root = last_symbol
                last_symbol += "/0"
                list_init_brace_depth = brace_depth
                list_idx = -1

            if t.kind == TokenKind.RBRACKET:
                in_list = False
                last_symbol = list_root

            prev_token_kind = t.kind

        return 0

    # ---------------- lookups / checks ----------------

    @classmethod
    def find_variable_with_name(cls, symbol_to_find: str) -> Optional[VariableDeclaration]:
        for var in cls.variables:
            if var.name == symbol_to_find:
                return var
        return None

    @classmethod
    def check_shape_fields(cls, base_path: str, fields: List[Tuple[str, TypeName]]) -> bool:
        all_ok = True
        for field, expected_type in fields:
            full_path = f"{base_path}/{field}"
            var = cls.find_variable_with_name(full_path)
            if var is None:
                print(f"{full_path} is a required parameter and must exist!", file=sys.stderr)
                all_ok = False
            elif var.type != expected_type:
                print(
                    f"{full_path} is of type '{var_type_to_string(var.type)}' "
                    f"which doesn't match the required type '{var_type_to_string(expected_type)}'!",
                    file=sys.stderr,
                )
                all_ok = False
        return all_ok

    @classmethod
    def check_3d_shape(cls, shape_path: str) -> bool:
        type_var = cls.find_variable_with_name(shape_path + "/Type")
        if type_var is None:
            print(f"{shape_path}/Type is a required parameter and must exist!", file=sys.stderr)
            return False
        if type_var.type != TypeName.STRING:
            print(
                f"{shape_path}/Type is of type '{var_type_to_string(type_var.type)}' "
                f"which doesn't match the required type 'String'!",
                file=sys.stderr,
            )
            return False

        tag = type_var.value
        if tag == '"Cylinder"':
            return cls.check_shape_fields(shape_path, [("Diameter", TypeName.LENGTH), ("Length", TypeName.LENGTH)])
        elif tag == '"Cone"':
            return cls.check_shape_fields(shape_path, [("Diameter", TypeName.LENGTH), ("Length", TypeName.LENGTH)])
        elif tag == '"Sphere"':
            return cls.check_shape_fields(shape_path, [("Radius", TypeName.LENGTH)])
        elif tag == '"Cuboid"':
            return cls.check_shape_fields(
                shape_path,
                [("Length", TypeName.LENGTH), ("Width", TypeName.LENGTH), ("Height", TypeName.LENGTH)],
            )
        elif tag == '"Compound"':
            ok1 = cls.check_3d_shape(shape_path + "/Shape1")
            ok2 = cls.check_3d_shape(shape_path + "/Shape2")
            return ok1 and ok2
        else:
            print(f"{tag} is not a valid 3D shape at {shape_path}", file=sys.stderr)
            return False

    @classmethod
    def check_optional_group(cls, base_path: str, fields: List[Tuple[str, TypeName]]) -> bool:
        present_count = 0
        for field, _expected_type in fields:
            if cls.find_variable_with_name(base_path + "/" + field) is not None:
                present_count += 1
        if present_count == 0:
            return True
        if present_count == len(fields):
            return cls.check_shape_fields(base_path, fields)

        print(
            f"{base_path} is partially defined \u2014 either all of its fields "
            f"must be present, or none of them!",
            file=sys.stderr,
        )
        return False

    @classmethod
    def find_custom_groups(cls) -> Set[str]:
        known_components = {"Name", "NoseCone", "BodyTube", "Fins", "Motor"}
        found: Set[str] = set()
        for var in cls.variables:
            first_slash = var.name.find('/')
            if first_slash == -1:
                continue
            second_slash = var.name.find('/', first_slash + 1)
            if second_slash != -1:
                component = var.name[first_slash + 1:second_slash]
            else:
                component = var.name[first_slash + 1:]
            if component not in known_components:
                found.add(component)
        return found

    @classmethod
    def check_custom_group(cls, group_name: str) -> bool:
        base = "Rocket/" + group_name

        if not cls.check_3d_shape(base + "/Shape"):
            return False

        if not cls.check_shape_fields(base, [("Material", TypeName.DENSITY)]):
            return False

        has_top = cls.find_variable_with_name(base + "/Position_From_Top") is not None
        has_bottom = cls.find_variable_with_name(base + "/Position_From_Bottom") is not None

        if has_top and has_bottom:
            print(f"{base} can't have both Position_From_Top and Position_From_Bottom!", file=sys.stderr)
            return False
        if not has_top and not has_bottom:
            print(f"{base} must have either Position_From_Top or Position_From_Bottom!", file=sys.stderr)
            return False

        which = "Position_From_Top" if has_top else "Position_From_Bottom"
        return cls.check_shape_fields(base, [(which, TypeName.LENGTH)])

    # ---------------- semantic_analysis ----------------

    @classmethod
    def semantic_analysis(cls) -> int:
        for path, expected_type in SYMBOLS_NEEDED:
            var = cls.find_variable_with_name(path)
            if var is None:
                print(f"{path} is a required parameter and must exist!", file=sys.stderr)
                return 1
            else:
                if var.type != expected_type:
                    print(
                        f"{path} is of type '{var_type_to_string(var.type)}' "
                        f"which doesn't match the required type '{var_type_to_string(expected_type)}'!",
                        file=sys.stderr,
                    )
                    return 1

        # Check shapes.
        # 1. Rocket/Fins/Shape/Type
        type_var = cls.find_variable_with_name("Rocket/Fins/Shape/Type")
        if type_var is None:
            print("Rocket/Fins/Shape/Type is a required parameter and must exist!", file=sys.stderr)
            return 1
        elif type_var.type != TypeName.STRING:
            print(
                f"Rocket/Fins/Shape/Type is of type '{var_type_to_string(type_var.type)}' "
                f"which doesn't match the required type 'String'!",
                file=sys.stderr,
            )
            return 1
        else:
            var = type_var
            shape_base = "Rocket/Fins/Shape"

            if var.value == '"Trapezoid"':
                if not cls.check_shape_fields(
                    shape_base,
                    [
                        ("RootChord", TypeName.LENGTH),
                        ("TipChord", TypeName.LENGTH),
                        ("Height", TypeName.LENGTH),
                        ("Side2", TypeName.LENGTH),
                    ],
                ):
                    return 1
            elif var.value == '"Rectangle"':
                if not cls.check_shape_fields(
                    shape_base, [("Length", TypeName.LENGTH), ("Width", TypeName.LENGTH)]
                ):
                    return 1
            elif var.value == '"Parallelogram"':
                if not cls.check_shape_fields(
                    shape_base,
                    [("Length", TypeName.LENGTH), ("Side2", TypeName.LENGTH), ("Height", TypeName.LENGTH)],
                ):
                    return 1
            elif var.value == '"Polygon"':
                # Max parsed points = 32
                # NOTE: faithfully ported from the original, which returns 1
                # unconditionally on both branches of the inner if/else
                # (i.e. it always bails after the very first point). This
                # looks like a bug in the C++ source but is kept as-is here
                # for an apples-to-apples benchmark.
                for i in range(32):
                    x = cls.find_variable_with_name(f"Rocket/Fins/Shape/Points/{i}/x")
                    y = cls.find_variable_with_name(f"Rocket/Fins/Shape/Points/{i}/y")
                    if x is None or y is None:
                        if i < 3:
                            print("A polygon can't have less than 3 vertices!", file=sys.stderr)
                        return 1
                    else:
                        if x.type != TypeName.LENGTH or y.type != TypeName.LENGTH:
                            print(
                                "All polygon coordinates (x and y) need to be in a "
                                "length unit, like cm.",
                                file=sys.stderr,
                            )
                        return 1
            else:
                print(f"{shape_base}/Type '{var.value}' is not a valid 2D shape for Fins!", file=sys.stderr)

        # 2: 3D things.
        if not cls.check_3d_shape("Rocket/Motor/Shape"):
            return 1

        if not cls.check_optional_group(
            "Rocket/NoseCone/Shoulder",
            [("Diameter", TypeName.LENGTH), ("Length", TypeName.LENGTH)],
        ):
            return 1

        if not cls.check_optional_group(
            "Rocket/NoseCone/Parachute",
            [("Diameter", TypeName.LENGTH), ("Thickness", TypeName.LENGTH), ("Material", TypeName.DENSITY)],
        ):
            return 1

        has_curve = cls.find_variable_with_name("Rocket/Motor/Curve/0/time") is not None
        if has_curve:
            for i in range(32):
                time_var = cls.find_variable_with_name(f"Rocket/Motor/Curve/{i}/time")
                force_var = cls.find_variable_with_name(f"Rocket/Motor/Curve/{i}/force")
                if time_var is None or force_var is None:
                    if i == 0:
                        return 1
                else:
                    if time_var.type != TypeName.TIME or force_var.type != TypeName.FORCE:
                        print(
                            "All time entries in the trust curve need to be in Time "
                            "units, while all force entries need to be in force units.",
                            file=sys.stderr,
                        )
                        return 1

        groups = cls.find_custom_groups()
        for group in groups:
            cls.check_custom_group(group)  # return value discarded, matches original

        return 0

    # TODO (ported comment): a separate flight_analysis pass should catch
    # things like "shoulder of nose cone bigger than body tube", mass vs body
    # tube size, and CP/CG/thrust-to-weight stability checks. That physics
    # middleware belongs outside the parser.

    # ---------------- transpiler ----------------

    @classmethod
    def transpiler(cls) -> int:
        nosecone_type = cls.find_variable_with_name("Rocket/NoseCone/Type").value
        radius = float(cls.find_variable_with_name("Rocket/NoseCone/Diameter").value) / 2.0
        print(cls.find_variable_with_name("Rocket/NoseCone/Length").value)
        length = float(cls.find_variable_with_name("Rocket/NoseCone/Length").value)
        nose_cone_length = float(cls.find_variable_with_name("Rocket/NoseCone/Length").value)
        profile: List[Point] = []

        print(cls.find_variable_with_name("Rocket/NoseCone/Thickness").value)
        thickness = float(cls.find_variable_with_name("Rocket/NoseCone/Thickness").value)

        if nosecone_type == '"Conic"':
            def y(x: float) -> float:
                return radius * x / length
        elif nosecone_type == '"Parabolic"':
            k = radius / math.sqrt(length)

            def y(x: float) -> float:
                return k * math.sqrt(x)
        elif nosecone_type == '"Elliptical"':
            def y(x: float) -> float:
                t = (length - x) / length
                return radius * math.sqrt(1 - t * t)
        elif nosecone_type == '"Ogive"':
            rho = (radius * radius + length * length) / (2 * radius)

            def y(x: float) -> float:
                return math.sqrt(rho * rho - (length - x) * (length - x)) + radius - rho
        elif nosecone_type == '"Haack"':
            def y(x: float) -> float:
                u = 1 - 2 * x / length
                theta = math.acos(u)
                return radius * math.sqrt(theta - u * math.sqrt(1 - u * u)) / math.sqrt(math.pi)
        else:
            def y(x: float) -> float:
                return radius * x / length

        large_mesh = False
        if length / K_LAYER_THICKNESS > 100000:
            print(
                "The nose cone has more than 100000 layers and computation may take "
                "significant time and resources.\n"
                f"Estimated number of layers is {int(length / K_LAYER_THICKNESS)}\n"
                "A print will be added on the completion of every 10000 layers. "
            )
            large_mesh = True

        x = 0.0
        while x <= length:
            if large_mesh and (int(x / K_LAYER_THICKNESS) % 10000 == 0):
                print(
                    f"[{int(x / K_LAYER_THICKNESS)}/{int(length / K_LAYER_THICKNESS)}]"
                    " - Layers complete. \r",
                    end="",
                )
            profile.append(Point(x, y(x)))
            x += K_LAYER_THICKNESS

        # As per the syntactic checker, if one shoulder field exists, both must.
        shoulder_length_var = cls.find_variable_with_name("Rocket/NoseCone/Shoulder/Length")
        shoulder_diameter_var = cls.find_variable_with_name("Rocket/NoseCone/Shoulder/Diameter")
        if shoulder_length_var is not None:
            shoulder_length = float(shoulder_length_var.value)
            shoulder_diameter = float(shoulder_diameter_var.value)
            profile.append(Point(length, shoulder_diameter / 2))
            profile.append(Point(length + shoulder_length, shoulder_diameter / 2))
            profile.append(Point(length + shoulder_length, shoulder_diameter / 2 - thickness))
            profile.append(Point(length - thickness, shoulder_diameter / 2 - thickness))

        x = length - thickness
        while x >= 0:
            inner_x = max(x - thickness, 0.0)
            inner_y = y(inner_x) - thickness
            if inner_y < 0:
                inner_y = 0.0
            profile.append(Point(x, inner_y))
            x -= 0.0001

        # Body tube: just 2 conceptual lathe points, expanded to a thin-walled ring.
        body_tube_length_var = cls.find_variable_with_name("Rocket/BodyTube/Length")
        body_tube_diameter_var = cls.find_variable_with_name("Rocket/BodyTube/Diameter")
        body_tube_thickness = float(cls.find_variable_with_name("Rocket/BodyTube/Thickness").value)
        body_length = float(body_tube_length_var.value)
        body_radius = float(body_tube_diameter_var.value) / 2.0

        cylinder: List[Point] = [
            Point(0, body_radius),
            Point(body_length, body_radius),
            Point(body_length, body_radius - body_tube_thickness),
            Point(0, body_radius - body_tube_thickness),
            Point(0, body_radius),  # Seal
        ]

        try:
            out_file = open("out.html", "w")
        except OSError:
            print("Error opening file!", file=sys.stderr)
            return 1

        # Fins.
        fin_points: List[Point] = []
        fin_type = cls.find_variable_with_name("Rocket/Fins/Shape/Type").value
        fin_thickness = float(cls.find_variable_with_name("Rocket/Fins/Thickness").value)
        count = int(float(cls.find_variable_with_name("Rocket/Fins/Count").value))
        position_from_bottom = float(cls.find_variable_with_name("Rocket/Fins/Position_From_Bottom").value)

        if fin_type == '"Trapezoid"':
            root_chord = float(cls.find_variable_with_name("Rocket/Fins/Shape/RootChord").value)
            tip_chord = float(cls.find_variable_with_name("Rocket/Fins/Shape/TipChord").value)
            side_2 = float(cls.find_variable_with_name("Rocket/Fins/Shape/Side2").value)
            height = float(cls.find_variable_with_name("Rocket/Fins/Shape/Height").value)
            if side_2 < height:
                print("Side 2 of a valid trapezoid can't be less than the height.", file=sys.stderr)
                out_file.close()
                return 1
            offset = math.sqrt(side_2 * side_2 - height * height)
            fin_points.append(Point(root_chord, 0))
            fin_points.append(Point(tip_chord - offset, height))
            fin_points.append(Point(-offset, height))
            fin_points.append(Point(0, 0))
        elif fin_type == '"Rectangle"':
            f_length = float(cls.find_variable_with_name("Rocket/Fins/Shape/Length").value)
            width = float(cls.find_variable_with_name("Rocket/Fins/Shape/Width").value)
            fin_points.append(Point(f_length, 0))
            fin_points.append(Point(f_length, width))
            fin_points.append(Point(0, width))
            fin_points.append(Point(0, 0))
        elif fin_type == '"Parallelogram"':
            f_length = float(cls.find_variable_with_name("Rocket/Fins/Shape/Length").value)
            height = float(cls.find_variable_with_name("Rocket/Fins/Shape/Width").value)
            side_2 = float(cls.find_variable_with_name("Rocket/Fins/Shape/Side2").value)
            if side_2 < height:
                print("Side 2 of a valid trapezoid can't be less than the height.", file=sys.stderr)
                out_file.close()
                return 1
            offset = math.sqrt(side_2 * side_2 - height * height)
            fin_points.append(Point(f_length, 0))
            fin_points.append(Point(f_length - offset, height))
            fin_points.append(Point(-offset, height))
            fin_points.append(Point(0, 0))
        elif fin_type == '"Polygon"':
            i = 0
            x_var = cls.find_variable_with_name(f"Rocket/Fins/Shape/Points/{i}/x")
            y_var = cls.find_variable_with_name(f"Rocket/Fins/Shape/Points/{i}/y")
            while x_var is not None and y_var is not None:
                # NOTE: original pushes (y, y) here, not (x, y) -- ported as-is (bug preserved).
                fin_points.append(Point(float(y_var.value), float(y_var.value)))
                i += 1
                x_var = cls.find_variable_with_name(f"Rocket/Fins/Shape/Points/{i}/x")
                y_var = cls.find_variable_with_name(f"Rocket/Fins/Shape/Points/{i}/y")

        # ---- write the three.js / STL-exporting HTML ----
        out_file.write("<!DOCTYPE html>\n")
        out_file.write("<html>\n")
        out_file.write("<head>\n")
        out_file.write("    <meta charset=\"utf-8\">\n")
        out_file.write("    <title>Rocket Transpiled STL Exporter</title>\n")
        out_file.write("    \n")
        out_file.write("    <script type=\"importmap\">\n")
        out_file.write("      {\n")
        out_file.write("        \"imports\": {\n")
        out_file.write("          \"three\": \"https://unpkg.com/three@0.160.0/build/three.module.js\",\n")
        out_file.write("          \"three/addons/\": \"https://unpkg.com/three@0.160.0/examples/jsm/\"\n")
        out_file.write("        }\n")
        out_file.write("      }\n")
        out_file.write("    </script>\n")
        out_file.write("</head>\n")
        out_file.write("<body>\n")
        out_file.write("    <h1>Generating rocket profile and exporting STL...</h1>\n")
        out_file.write("    <script type=\"module\">\n")
        out_file.write("        import * as THREE from 'three';\n")
        out_file.write("        import { STLExporter } from 'three/addons/exporters/STLExporter.js';\n\n")
        out_file.write("        function downloadSTL(mesh, filename) {\n")
        out_file.write("            const exporter = new STLExporter();\n")
        out_file.write("            const result = exporter.parse(mesh, { binary: true });\n")
        out_file.write("            const blob = new Blob([result], { type: 'application/octet-stream' });\n")
        out_file.write("            const link = document.createElement('a');\n")
        out_file.write("            link.href = URL.createObjectURL(blob);\n")
        out_file.write("            link.download = filename;\n")
        out_file.write("            document.body.appendChild(link);\n")
        out_file.write("            link.click();\n")
        out_file.write("            document.body.removeChild(link);\n")
        out_file.write("        }\n\n")
        out_file.write("        // --- Nosecone ---\n")
        out_file.write("        const noseconePoints = [];\n")
        for p in profile:
            out_file.write(f"        noseconePoints.push(new THREE.Vector2({p.y}, {p.x}));\n")
        out_file.write("        const noseconeGeometry = new THREE.LatheGeometry(noseconePoints, 64);\n")
        out_file.write("        const noseconeMesh = new THREE.Mesh(noseconeGeometry);\n\n")
        out_file.write("        // --- Body Tube ---\n")
        out_file.write("        const bodyTubePoints = [];\n")
        for p in cylinder:
            out_file.write(f"        bodyTubePoints.push(new THREE.Vector2({p.y}, {p.x}));\n")
        out_file.write("        const bodyTubeGeometry = new THREE.LatheGeometry(bodyTubePoints, 64);\n")
        out_file.write("        const bodyTubeMesh = new THREE.Mesh(bodyTubeGeometry);\n\n")
        out_file.write("        // --- Export both, staggered slightly so the browser doesn't\n")
        out_file.write("        // treat the second download as a popup and block it ---\n")
        out_file.write("        downloadSTL(noseconeMesh, 'nosecone.stl');\n")
        out_file.write("        setTimeout(() => downloadSTL(bodyTubeMesh, 'bodytube.stl'), 300);\n\n")
        out_file.write("        console.log('STL downloads triggered!');\n")
        out_file.write("\n        // --- Fins ---\n")
        out_file.write("        const finShape = new THREE.Shape();\n")
        for i, p in enumerate(fin_points):
            if i == 0:
                out_file.write(f"        finShape.moveTo({p.x}, {p.y});\n")
            else:
                out_file.write(f"        finShape.lineTo({p.x}, {p.y});\n")
        out_file.write(
            f"        const finGeometry = new THREE.ExtrudeGeometry(finShape, "
            f"{{ depth: {fin_thickness}, bevelEnabled: false }});\n\n"
        )
        out_file.write("        const rocket = new THREE.Group();\n")
        out_file.write(f"        bodyTubeMesh.position.set(0, {nose_cone_length}, 0);\n")
        out_file.write("        rocket.add(noseconeMesh);\n")
        out_file.write("        rocket.add(bodyTubeMesh);\n\n")
        out_file.write(f"        const nFins = {count};\n")
        out_file.write(f"        const posFromBottom = {position_from_bottom};\n")
        out_file.write(f"        const bodyRadius = {body_radius};\n")
        out_file.write("        for (let i = 0; i < nFins; i++) {\n")
        out_file.write("            const finMesh = new THREE.Mesh(finGeometry);\n")
        out_file.write("            finMesh.rotateZ(Math.PI / 2); // orientation correction\n")
        out_file.write("            finMesh.rotateZ(Math.PI); // orientation correction\n")
        out_file.write("            finMesh.position.x = bodyRadius;\n")
        out_file.write("            const finPivot = new THREE.Object3D();\n")
        out_file.write("            finPivot.rotation.y = i * (2 * Math.PI / nFins);\n")
        out_file.write(f"            finPivot.position.y = posFromBottom + {nose_cone_length} + {body_length}\n")
        out_file.write("            finPivot.add(finMesh);\n")
        out_file.write("            rocket.add(finPivot);\n")
        out_file.write("        }\n\n")
        out_file.write("        rocket.updateMatrixWorld(true);\n")
        out_file.write("        downloadSTL(rocket, 'rocket.stl');\n")
        out_file.write("    </script>\n")
        out_file.write("</body>\n")
        out_file.write("</html>\n")
        out_file.close()
        return 0

    # ---------------- Compile ----------------

    @classmethod
    def compile(cls) -> int:
        start = time.perf_counter()

        def report_and_fail() -> int:
            elapsed_us = (time.perf_counter() - start) * 1_000_000
            print(f"Time taken: {elapsed_us:.0f} microseconds")
            print("Failure!")
            return 1

        if cls.tokenize() != 0:
            return report_and_fail()
        if cls.parse() != 0:
            return report_and_fail()
        if cls.semantic_analysis() != 0:
            return report_and_fail()
        if cls.transpiler() != 0:
            return report_and_fail()

        elapsed_us = (time.perf_counter() - start) * 1_000_000
        print(f"Time taken: {elapsed_us:.0f} microseconds")
        print("Success!")
        return 0


def main() -> int:
    try:
        Parser.load_program("test.rpp")
    except RuntimeError as exc:
        print(exc, file=sys.stderr)
        return 1
    return Parser.compile()


if __name__ == "__main__":
    sys.exit(main())
