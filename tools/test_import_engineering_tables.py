import runpy
import tempfile
import unittest
from pathlib import Path


IMPORTER = runpy.run_path(str(Path(__file__).with_name("import-engineering-tables.py")))


class EngineeringTableImportTest(unittest.TestCase):
    def test_comma_labels_are_quoted_for_native_qsettings(self):
        labels=('Hřídele, drážky a ozubení','Shafts, splines and gears','Wellen, Verzahnungen und Zahnräder',
                'Arbres, cannelures et engrenages','Валы, шлицы и зубчатые передачи')
        converted=IMPORTER['directory_metadata']('[Directory]\nPreventRemoval=true\n',labels[0],labels[1],'fixture',False,labels)
        for language,label in zip(IMPORTER['LANGUAGES'],labels):
            self.assertIn(f'Label\\{language}="{label}"\n',converted)
            self.assertEqual(IMPORTER['ini_label'](converted,language),label)

    def test_empty_label_does_not_consume_the_next_ini_line(self):
        text = '[Directory]\nLabel\\en=\nLabel\\de=\nPreventRemoval=true\n'
        self.assertEqual(IMPORTER['ini_label'](text, 'en'), '')
        converted = IMPORTER['directory_metadata'](text, 'Vrtání', 'Drilling', 'fixture', False,
            ('Vrtání', 'Drilling', 'Bohren', 'Perçage', 'Сверление'))
        self.assertIn('Label\\en=Drilling\n', converted)
        self.assertIn('Label\\de=Bohren\n', converted)
        self.assertIn('PreventRemoval=true\n', converted)
        self.assertNotIn('=Label\\', converted)

    def test_factory_catalog_has_complete_labels_and_reviewed_storage_names(self):
        catalog = IMPORTER['DIRECTORY_CATALOG']
        self.assertEqual(len(catalog), 311)
        retired = '51-ENGINEERING_CALCULATIONS/02-E-konstukter'
        self.assertNotIn(retired, catalog)
        for folder in (retired, '51-CALCULATIONS/02-E-DESIGN'):
            self.assertFalse(IMPORTER['allowed_content'](Path(folder)/'0000-index/index_cs.html'))
        for source, row in catalog.items():
            self.assertEqual(set(row['labels']), set(IMPORTER['LANGUAGES']))
            self.assertTrue(all(value.strip() and 'Label\\' not in value and 'translated' not in value.lower()
                                for value in row['labels'].values()), source)
            if source != '.':
                # Reviewed stock families may now introduce a grouping folder.
                self.assertRegex(row['storage'], r'^[A-Z0-9]+(?:[-.][A-Z0-9]+)*(?:/[A-Z0-9]+(?:[-.][A-Z0-9]+)*)*$')
        shaft = catalog['04-HRIDELE, DRAZKY A OZUBENI/06-Ozubeni']
        self.assertEqual(shaft['labels']['en'], 'Gears')
        self.assertEqual(shaft['storage'], '01-GEARS')
        self.assertEqual(shaft['destination'], '18-TRANSMISSIONS/01-GEARS')
        keys = catalog['08-PERA A DRAZKY/04-Pera usecova']
        self.assertEqual(keys['labels']['en'], 'Woodruff keys')

    def test_imports_reference_content_and_migrates_metadata(self):
        temporary_root = Path(__file__).resolve().parents[1] / "build"
        temporary_root.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=temporary_root) as temporary:
            root = Path(temporary)
            source = root / "04-MECHANICAL_TABLES"
            destination = root / "config" / "lib" / "03-ENGINEERING-TABLES"
            child = source / "01-A very long visible engineering directory"
            index = child / "0000-index"
            index.mkdir(parents=True)
            common = source / "0000-index"
            common.mkdir(parents=True)
            (common / "common.css").write_text("body{background:url(icon.png)}", encoding="utf-8")
            (common / "icon.png").write_bytes(b"icon")
            (index / "metadata.ini").write_text(
                "[Directory]\nLabel\\cs=Viditelný název\nVersion=2\n\n"
                "[Parts]\nrow\\value=42\n",
                encoding="utf-8",
            )
            (index / "01.png").write_bytes(b"png")
            (child / "table.pdf").write_bytes(b"pdf")
            (child / "legacy.prt.7").write_bytes(b"cad")
            (index / "index_cs.html").write_text('<link href="../../0000-index/common.css">legacy', encoding="utf-8")
            (index / "style.css").write_text("body{}", encoding="utf-8")
            (index / "table.js").write_text("void 0", encoding="utf-8")
            destination.mkdir(parents=True)
            (destination / "README.md").write_text("reserved", encoding="utf-8")

            report = IMPORTER["import_tree"](source, destination)
            mapping, _, _ = IMPORTER["plan_import"](source)
            compact = destination / mapping[child]
            metadata = (compact / "0000-index" / "metadata.ini").read_text(encoding="utf-8")
            self.assertEqual(report["files"], 9)
            self.assertEqual(report["verifiedFiles"], 9)
            self.assertEqual(report["localizedHtml"], 1)
            self.assertEqual(report["verifiedTransformedFiles"], 1)
            self.assertEqual(report["verifiedMetadata"], 2)
            self.assertEqual(len(report["contentTreeSha256"]), 64)
            self.assertIn("Version=3", metadata)
            self.assertIn("Kind=directory", metadata)
            self.assertIn("Label\\cs=Viditelný název", metadata)
            self.assertIn("Label\\en=A very long visible engineering directory", metadata)
            self.assertIn("row\\value=42", metadata)
            self.assertTrue((compact / "table.pdf").is_file())
            self.assertTrue((compact / "0000-index" / "01.png").is_file())
            self.assertFalse(any(destination.rglob("*.prt*")))
            self.assertTrue((compact / "0000-index" / "index_cs.html").is_file())
            self.assertIn('href="assets/common.css"',(compact / "0000-index" / "index_cs.html").read_text(encoding="utf-8"))
            self.assertTrue((compact / "0000-index" / "assets" / "common.css").is_file())
            self.assertTrue((compact / "0000-index" / "assets" / "icon.png").is_file())
            self.assertTrue((compact / "0000-index" / "style.css").is_file())
            self.assertTrue((compact / "0000-index" / "table.js").is_file())
            self.assertNotIn("d001", compact.parts)
            self.assertLessEqual(report["maximumPackageMemberLength"], 180)
            verified = IMPORTER["verify_import"](source, destination)
            self.assertEqual(verified["contentTreeSha256"], report["contentTreeSha256"])

    def test_gear_relocation_keeps_identity_and_cross_category_links(self):
        with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parents[1]/'build') as temporary:
            root=Path(temporary);source=root/'04-MECHANICAL_TABLES';destination=root/'out'
            shaft=source/'04-HRIDELE, DRAZKY A OZUBENI'
            gear=shaft/'06-Ozubeni'
            for path in (shaft,gear):
                (path/'0000-index').mkdir(parents=True,exist_ok=True)
            (shaft/'0000-index/index_cs.html').write_text('<a href="../06-Ozubeni/0000-index/index_cs.html">gear</a>',encoding='utf-8')
            (gear/'0000-index/index_cs.html').write_text('<a href="../../0000-index/index_cs.html">shaft</a>',encoding='utf-8')
            IMPORTER['import_tree'](source,destination)
            newgear=destination/'18-TRANSMISSIONS/01-GEARS/0000-index'
            newshaft=destination/'04-SHAFTS-SPLINES-GEARS/0000-index'
            self.assertTrue(newgear.is_dir())
            self.assertFalse((newshaft.parent/'06-GEARS').exists())
            self.assertIn('../../18-TRANSMISSIONS/01-GEARS/0000-index/index_cs.html',(newshaft/'index_cs.html').read_text(encoding='utf-8'))
            self.assertIn('../../../04-SHAFTS-SPLINES-GEARS/0000-index/index_cs.html',(newgear/'index_cs.html').read_text(encoding='utf-8'))
            import uuid
            expected=uuid.uuid5(IMPORTER['NAMESPACE'],gear.relative_to(source).as_posix())
            self.assertIn('Id='+str(expected),(newgear/'metadata.ini').read_text(encoding='utf-8'))


if __name__ == "__main__":
    unittest.main()
