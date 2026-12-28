"""Experimental IFC4 coordination handoff from explicitly selected ZIMA-CAD snapshots.

Uses the application CLI for the entire native read, including Assembly transforms.
The IFC carries a tessellation in millimetres. Never use it to reconstruct design
dimensions or to assign semantic identities to native faces.
"""
import argparse
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile
import uuid

import ifcopenshell as ifc
import ifcopenshell.validate
from ifcopenshell.api import aggregate, context, geometry, material, project, pset, root, spatial, system, unit
import numpy as np


CLASSES = {"IfcPipeSegment", "IfcPipeFitting", "IfcValve", "IfcFireSuppressionTerminal",
           "IfcBeam", "IfcColumn", "IfcPlate", "IfcElementAssembly", "IfcBuildingElementProxy"}


def read_mesh(path):
    vertices, faces, index = [], [], {}
    facet = struct.Struct("<12fH")
    with path.open("rb") as stream:
        stream.seek(80)
        count, = struct.unpack("<I", stream.read(4))
        if not 0 < count <= 2_000_000 or path.stat().st_size != 84 + facet.size * count:
            raise ValueError("Invalid or oversized binary STL")
        for _ in range(count):
            values = facet.unpack(stream.read(facet.size))
            triangle = []
            for i in (3, 6, 9):
                point = values[i:i+3]
                if not all(map(math.isfinite, point)):
                    raise ValueError("Invalid coordinate")
                if point not in index:
                    vertices.append(point)
                    index[point] = len(vertices)
                triangle.append(index[point])
            if len(set(triangle)) != 3:
                raise ValueError("Collapsed triangle in coordination mesh")
            faces.append(triangle)
    return vertices, faces


def snapshot(cli, config, source):
    if source.suffix.lower() not in {".prtz", ".asmz"} or not source.is_file():
        raise ValueError(f"Expected a saved native Part or Assembly at {source}")
    with tempfile.TemporaryDirectory() as work:
        commands = [("open", {"path": str(source)}), ("document.parameters.get", {}),
                    ("export.stl", {"path": "geometry.stl"})]
        args = [str(cli), "--working-directory", work, "--config", str(config)]
        for command, arguments in commands:
            args.extend(["--command", json.dumps({"command": command, "arguments": arguments})])
        run = subprocess.run(args, cwd=work, capture_output=True, timeout=300)
        results = [json.loads(line) for line in run.stdout.splitlines() if line.strip()]
        if run.returncode or len(results) != 3 or not all(item["ok"] for item in results):
            raise ValueError(f"Native export failed for {source}")
        data = results[1]["data"]
        fields = {p["key"]: p["values"].get("", "") for p in data["parameters"]}
        return data["document"], fields, read_mesh(Path(work) / "geometry.stl")


def frame(item):
    result = np.eye(4)
    for column, key, default in [(0, "x", [1, 0, 0]), (2, "z", [0, 0, 1]), (3, "origin_mm", [0, 0, 0])]:
        v = np.asarray(item.get(key, default), dtype=float)
        if v.shape != (3,) or not np.isfinite(v).all():
            raise ValueError(f"Invalid frame vector {key}")
        result[:3, column] = v
    result[:3, 1] = np.cross(result[:3, 2], result[:3, 0])
    rotation = result[:3, :3]
    if not np.allclose(rotation.T @ rotation, np.eye(3), atol=1e-10, rtol=0):
        raise ValueError("Provide perpendicular unit X and Z directions")
    return result


def build(job, directory, cli, config):
    model = project.create_file(version="IFC4")
    namespace = uuid.UUID(job["project_uuid"])
    keys, ports, systems, materials, sources = set(), {}, {}, {}, {}

    def identify(obj, key):
        if not key or key in keys:
            raise ValueError(f"Duplicate or empty identifier {key}")
        keys.add(key)
        obj.GlobalId = ifc.guid.compress(uuid.uuid5(namespace, key).hex)
        return obj

    def create(kind, key, name):
        return identify(root.create_entity(model, ifc_class=kind, name=name), key)

    site_project = create("IfcProject", "project", job["name"])
    mm = unit.add_si_unit(model, unit_type="LENGTHUNIT", prefix="MILLI")
    unit.assign_unit(model, units=[mm])
    base = context.add_context(model, context_type="Model")
    body = context.add_context(model, context_type="Model", context_identifier="Body",
                               target_view="MODEL_VIEW", parent=base)
    building = create("IfcBuilding", "building", job["name"])
    storey = create("IfcBuildingStorey", "level", job.get("level", job["name"]))
    aggregate.assign_object(model, products=[building], relating_object=site_project)
    aggregate.assign_object(model, products=[storey], relating_object=building)
    if not job["products"]:
        raise ValueError("Empty coordination job")
    for item in job["products"]:
        kind, key = item["class"], item["id"]
        if kind not in CLASSES or not key:
            raise ValueError("Unsupported product class or missing occurrence ID")
        source = (directory / item["source"]).resolve()
        if source not in sources:
            sources[source] = snapshot(cli, config, source)
        doc_id, fields, (vertices, triangles) = sources[source]
        product = create(kind, "product/" + key, item.get("name") or fields.get("name") or key)
        spatial.assign_container(model, products=[product], relating_structure=storey)
        placement = frame(item)
        geometry.edit_object_placement(model, product=product, matrix=placement.copy(), is_si=False)
        points = model.createIfcCartesianPointList3D(vertices)
        mesh = model.createIfcTriangulatedFaceSet(points, None, None, triangles, None)
        shape = model.createIfcShapeRepresentation(body, "Body", "Tessellation", [mesh])
        geometry.assign_representation(model, product=product, representation=shape)
        # Export only the explicitly selected shared parameter values.
        properties = {name: fields[name] for name in item.get("parameters", [])}
        properties["SourceDocumentId"] = doc_id
        pset.edit_pset(model, pset=pset.add_pset(model, product=product, name="ZIMA_Parameters"),
                       properties=properties)
        if item.get("manufacturer") or item.get("article"):
            info = pset.add_pset(model, product=product, name="Pset_ManufacturerTypeInformation")
            pset.edit_pset(model, pset=info, properties={attr: item[k] for attr, k in
                           (("Manufacturer", "manufacturer"), ("ArticleNumber", "article")) if item.get(k)})
        stock = item.get("material", fields.get("material"))
        if stock:
            if stock not in materials:
                materials[stock] = material.add_material(model, name=stock)
            material.assign_material(model, products=[product], material=materials[stock])
        network = item.get("system")
        if (network or item.get("ports")) and not product.is_a("IfcDistributionElement"):
            raise ValueError("Ports and systems require a distribution element")
        if network:
            if network not in systems:
                systems[network] = create("IfcDistributionSystem", "system/" + network, network)
            system.assign_system(model, products=[product], system=systems[network])
        for connection in item.get("ports", []):
            name = connection["id"]
            if not name or "origin_mm" not in connection or "z" not in connection:
                raise ValueError("Each port needs an ID, position and outward Z direction")
            port = identify(system.add_port(model, element=product), "port/" + name)
            port.Name = name
            absolute = placement @ frame(connection)
            geometry.edit_object_placement(model, product=port, matrix=absolute.copy(), is_si=False)
            ports[name] = (port, absolute, network, key)
    used = set()
    for a, b in job.get("connections", []):
        first, u, left, parent = ports[a]
        second, v, right, child = ports[b]
        if parent == child or left != right or used.intersection((a, b)):
            raise ValueError("Incompatible or occupied ports")
        if np.linalg.norm(u[:3, 3]-v[:3, 3]) > 1e-6 or np.linalg.norm(u[:3, 2]+v[:3, 2]) > 1e-8:
            raise ValueError("Port origins must coincide and outward directions must oppose")
        system.connect_port(model, port1=first, port2=second, direction="SOURCE")
        used.update((a, b))
    return model


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("job", "output", "--cli", "--config"):
        parser.add_argument(name, type=Path, **({"required": True} if name.startswith("--") else {}))
    args = parser.parse_args()
    if args.output.suffix.lower() != ".ifc" or args.output.exists():
        parser.error("Choose a new .ifc path")
    job = json.loads(args.job.read_text(encoding="utf-8-sig"))
    model = build(job, args.job.parent, args.cli.resolve(), args.config.resolve())
    data = model.to_string()
    reopened = ifc.file.from_string(data)
    log = ifcopenshell.validate.json_logger()
    ifcopenshell.validate.validate(reopened, log)
    if log.statements:
        raise ValueError(log.statements[0]["message"])
    with args.output.open("x", encoding="utf-8", newline="\n") as out:
        out.write(data)
    print(f"IFC4: {len(job['products'])} products, {len(model.by_type('IfcDistributionPort'))} ports")


if __name__ == "__main__":
    main()
