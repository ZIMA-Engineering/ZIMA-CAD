"""Exercise the embedded admin UI with a disposable loopback server and Playwright."""

import os
import re
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request

from playwright.sync_api import expect, sync_playwright


def choose_menu(page, key, value):
    page.click(f"#{key}Button")
    page.click(f'#{key}Menu [data-value="{value}"]')
    assert not page.is_visible(f"#{key}Menu")
    assert page.input_value(f"#{key}") == value


def check_languages(page):
    labels = page.request.get(page.url.split("/?")[0] + "/labels.json").json()
    languages = page.locator("#lang option").evaluate_all("options => options.map(o=>o.value)")
    assert set(languages) == {"cs", "en", "de", "fr", "ru", "it", "pl"}
    for key, translations in labels.items():
        assert len(translations) == len(languages) and all(t.strip() for t in translations), key
        assert len({tuple(sorted(re.findall(r"{\w+}", text))) for text in translations}) == 1, key
    for i, lang in enumerate(languages):
        choose_menu(page, "lang", lang)
        assert page.get_attribute("html", "lang") == lang
        assert page.get_attribute("#userFilter", "placeholder") == labels["findUser"][i]
        for key, value in page.locator("[data-t]").evaluate_all("els => els.map(e=>[e.dataset.t,e.textContent])"):
            assert value == labels[key][i], (lang, key)
    choose_menu(page, "lang", "en")


def check_saved_accounts(browser, url):
    # Exercise the same closed shadow tree as the embedded browser with a
    # disposable, in-memory bridge and no passwords.
    script = Path(__file__).resolve().parents[2] / "cpp/browser/password_manager.js"
    page = browser.new_page(viewport={"width": 1280, "height": 800})
    page.goto(url)
    page.wait_for_selector("#login")
    initial = page.locator("#login").bounding_box()["width"]
    page.evaluate("""() => {
        window.qt = {webChannelTransport:{}};
        window.QWebChannel = function(_, init) {
            let reply;
            init({objects:{zimaPasswordManager:{
                autofillReady:{connect(fn){reply=fn}},
                requestAutofill({requestId}) {
                    reply({requestId, availableUsernames:["admin","user2","user3","engineering.department.technical@example-company.invalid"],
                        savedAccountsLabel:"Test", chooseAccountLabel:"Test"});
                }
            }}});
        };
    }""")
    page.evaluate(script.read_text(encoding="utf-8"))
    layout = """() => {
        const card = document.querySelector('#login'), list = document.querySelector('#loginForm').__zimaState.chooserList;
        const rows = [...list.children].map(b=>b.getBoundingClientRect());
        const submit = card.querySelector('button').getBoundingClientRect();
        return [card.offsetWidth,list.scrollHeight-list.clientHeight,list.scrollWidth-list.clientWidth,
                rows.length,rows.every(r=>r.height===rows[0].height),submit.bottom<=innerHeight,
                submit.width===document.querySelector('#loginName').getBoundingClientRect().width];
    }"""
    w, dy, dx, count, single, visible, aligned = page.evaluate(layout)
    assert w > initial and dy == dx == 0 and count == 4 and single and visible and aligned, page.evaluate(layout)
    page.set_viewport_size({"width": 360, "height": 530})
    w, dy, dx, count, _, _, aligned = page.evaluate(layout)
    assert w <= 360 and dx == 0 and count == 4 and aligned
    page.evaluate("""() => {
        const list = document.querySelector('#loginForm').__zimaState.chooserList;
        for(let i=0;i<30;i++) list.appendChild(list.firstChild.cloneNode(true));
    }""")
    assert page.evaluate(layout)[1] > 0
    page.close()


def check_appearance(browser, url, password):
    page = browser.new_page(color_scheme="dark", viewport={"width": 360, "height": 700})
    page.goto(url)
    page.wait_for_selector("#login")
    assert page.get_attribute("html", "data-theme") == "dark"
    page.emulate_media(color_scheme="light")
    page.wait_for_selector("html[data-theme=light]")
    page.click("#langButton")
    menu = page.locator("#langMenu")
    bounds = menu.bounding_box()
    assert 0 <= bounds["x"] <= 360 - bounds["width"]
    assert menu.locator("button").evaluate_all("""items => items.length === 7 &&
        items.every(item => getComputedStyle(item,'::before').backgroundImage.includes('gradient'))""")
    page.keyboard.press("Home")
    page.keyboard.press("Enter")
    assert page.get_attribute("html", "lang") == "cs"
    page.click("#langButton")
    page.keyboard.press("Escape")
    assert not menu.is_visible() and page.locator("#langButton:focus").count()
    page.click("#themeButton")
    page.click("#loginTitle")
    assert not page.is_visible("#themeMenu")
    choose_menu(page, "theme", "dark")
    page.reload()
    page.wait_for_selector("#login")
    assert page.get_attribute("html", "data-theme") == "dark"
    submit = page.locator("#login button[form=loginForm]")
    assert submit.bounding_box()["width"] == page.locator("#loginName").bounding_box()["width"]
    page.set_viewport_size({"width": 1280, "height": 800})
    page.fill("#loginName", "admin")
    page.fill("#loginPass", password)
    page.keyboard.press("Enter")
    page.wait_for_selector("#admin")
    assert page.get_attribute("html", "data-theme") == "light"
    choose_menu(page, "theme", "dark")
    page.wait_for_selector("#themeButton:enabled")
    page.reload()
    page.wait_for_selector("#admin")
    assert page.input_value("#theme") == "dark"
    choose_menu(page, "theme", "light")
    page.wait_for_selector("#themeButton:enabled")
    image = {"name": "sample.png", "mimeType": "image/png",
             "buffer": page.screenshot(clip={"x": 0, "y": 0, "width": 100, "height": 36})}
    for action in ("adminCancel", "adminOK"):
        page.click("#admin")
        page.click("#logoTab")
        page.set_input_files("#logoFile", image)
        expect(page.locator("#logoPreview")).to_have_js_property("naturalWidth", 100)
        page.click("#" + action)
        page.wait_for_selector("#manage", state="hidden")
        if action == "adminCancel":
            assert page.get_attribute("#headerLogo", "src") == "/logo.svg"
    expect(page.locator("#headerLogo")).to_have_js_property("naturalWidth", 100)
    page.click("#logout")
    page.wait_for_selector("#login")
    assert page.input_value("#theme") == "dark"
    page.reload()
    page.wait_for_selector("#login")
    assert page.get_attribute("#headerLogo", "src") == "/logo.png"
    page.fill("#loginName", "admin")
    page.fill("#loginPass", password)
    submit.click()
    page.click("#admin")
    assert page.input_value("#theme") == "light"
    page.click("#logoTab")
    page.click("#resetLogo")
    page.click("#adminOK")
    page.wait_for_selector('#headerLogo[src="/logo.svg"]')
    choose_menu(page, "theme", "system")
    page.wait_for_selector("#themeButton:enabled")
    page.close()


def check_history(page):
    page.click("#loginsTab")
    expect(page.locator("#loginToday")).to_have_text("1")
    expect(page.locator("#loginWeek")).to_have_text("1")
    expect(page.locator("#loginRows .accepted").first).to_have_text("Successful")
    page.fill("#loginUser", "nobody")
    expect(page.locator("#loginEmpty")).to_be_visible()
    expect(page.locator("#loginToday")).to_have_text("1")
    page.fill("#loginUser", "AdM")
    expect(page.locator("#loginRows tr").first.locator("td").nth(1)).to_have_text("admin")
    page.fill("#loginFrom", "2021-01-02")
    page.fill("#loginTo", "2021-01-01")
    expect(page.locator("#issue")).to_be_visible()
    page.fill("#loginFrom", "2021-01-01")
    expect(page.locator("#loginEmpty")).to_be_visible()
    expect(page.locator("#issue")).to_be_hidden()
    page.fill("#loginFrom", "")
    page.fill("#loginTo", "")
    page.click("#loginFilters button")
    page.wait_for_selector("#loginRows time")
    page.set_viewport_size({"width": 360, "height": 700})
    assert page.locator("#manage").evaluate("el=>el.scrollWidth<=el.clientWidth+1")
    page.set_viewport_size({"width": 1280, "height": 800})
    page.click("#accountsTab")
    expect(page.locator("#loginRows tr")).to_have_count(0)


def check_users(page, password, home):
    expect(page.locator(".brand img")).not_to_have_js_property("naturalWidth", 0)
    page.wait_for_selector("#login")
    assert page.input_value("#loginName") == "autofilled"
    assert page.input_value("#loginPass") == "fixture-only"
    check_languages(page)
    page.fill("#loginName", "admin")
    page.fill("#loginPass", password)
    page.click("#login button")
    page.click("#admin")
    page.wait_for_selector("#users tr")
    assert 1080 <= page.locator("#manage").bounding_box()["width"] <= 1100
    # Exercise the actual font and table layout without changing an account.
    assert page.locator("#users td:first-child button").first.evaluate("""button => {
        const original = button.textContent;
        const height = button.offsetHeight;
        button.textContent = "first.last@example-engineering.com";
        const fits = button.offsetHeight === height && button.scrollWidth <= button.clientWidth;
        button.textContent = original;
        return fits;
    }""")
    assert page.get_by_role("button", name="Close", exact=True).is_visible()
    assert "STORAGE" not in page.inner_text("header")
    assert "STORAGE" in page.text_content("#home")
    assert not page.is_visible("#pair")
    assert not page.is_visible("#accountDetail")
    check_history(page)

    def select(name):
        page.locator("#users").get_by_role("button", name=name, exact=True).click()
        assert page.inner_text("#accountName") == name

    page.fill("#userFilter", "Example")
    page.click("#addUser")
    assert not page.is_visible("#accountList") and not page.is_visible("#adminActions")
    assert page.input_value("#username") == ""
    # Exercise the app's copy handler without reading or writing a real clipboard.
    page.evaluate("""() => {
        document.execCommand = cmd => {
            if (cmd !== 'copy') return false;
            const data = new DataTransfer();
            const e = new ClipboardEvent('copy', {clipboardData:data, cancelable:true});
            document.dispatchEvent(e);
            window.testCopy = data.getData('text/plain');
            return e.defaultPrevented;
        };
    }""")
    page.fill("#password", "manual-draft-only")
    page.check("#generate")
    first = page.input_value("#password")
    assert len(first) == 24 and not page.is_editable("#password")
    assert page.get_attribute("#password", "type") == "password"
    page.click("#showPassword")
    assert page.get_attribute("#password", "type") == "text"
    assert page.input_value("#password") == first
    page.uncheck("#generate")
    assert page.get_attribute("#password", "type") == "password"
    assert page.input_value("#password") == "manual-draft-only"
    page.check("#generate")
    assert first != page.input_value("#password")
    page.click("#cancelCreate")
    assert not page.input_value("#password")
    assert page.input_value("#userFilter") == "Example"
    for name in ("Customer A", "Customer B"):
        page.click("#addUser")
        page.fill("#username", name)
        assert not page.input_value("#password")
        page.check("#generate")
        preview = page.input_value("#password")
        assert len(preview) == 24
        page.click("#copyPassword")
        assert page.evaluate("window.testCopy") == preview
        page.evaluate("window.testCopy = null")
        page.click("#save")
        page.wait_for_selector("#passwordOutput #secret")
        assert page.inner_text("#accountName") == name
        assert page.input_value("#secret") == preview
        page.click("#copySecret")
        assert page.evaluate("window.testCopy") == preview
        page.evaluate("window.testCopy = null")
        assert not page.input_value("#password")
        assert page.input_value("#secret") not in page.inner_text("#users")
        generated = page.input_value("#secret")

    page.evaluate("delete document.execCommand")
    select("Customer A")
    assert not page.input_value("#secret")
    page.click("#credentials summary")
    page.check("#generate")
    replacement = page.input_value("#password")
    assert replacement and replacement != generated
    page.click("#save")
    page.wait_for_selector("#passwordOutput #secret")
    assert page.input_value("#secret") == replacement
    select("Customer B")
    assert not page.input_value("#secret") and not page.input_value("#password")
    select("Customer A")
    page.click("#disable")
    page.wait_for_selector("#users .selected .disabled")
    page.fill("#userFilter", "customer b")
    assert page.locator("#users tr").count() == 1
    assert not page.is_visible("#accountDetail")
    select("Customer B")
    assert page.is_visible("#users .selected .enabled")
    page.fill("#userFilter", "")
    select("admin")
    assert not page.is_visible("#actions")
    assert not page.is_visible("#rights")
    page.click("#pairTab")
    assert page.is_visible("#pair") and not page.is_visible("#users")
    assert page.inner_text("#createCode") == "Save source and create code"
    assert "10 minutes" in page.inner_text("#codeHint")
    page.fill("#source", "Test source")
    page.fill("#identity", "Publisher")
    page.click("#pair button")
    page.wait_for_selector("#codeOutput #secret")
    source = page.locator("#sources option").last.get_attribute("value")
    assert source and page.input_value("#sources") == source
    assert page.is_visible("#removeSource")
    page.select_option("#sources", "")
    page.fill("#source", " TEST source ")
    page.click("#createCode")
    page.wait_for_selector("#issue")
    assert "already exists" in page.inner_text("#issue")
    assert page.locator("#sources option").count() == 2
    page.fill("#source", "Temporary")
    page.click("#createCode")
    page.wait_for_selector("#codeOutput #secret")
    assert page.locator("#sources option:checked").inner_text() == "Temporary"
    page.once("dialog", lambda dialog: dialog.dismiss())
    page.click("#removeSource")
    assert page.locator("#sources option").count() == 3
    page.once("dialog", lambda dialog: dialog.accept())
    page.click("#removeSource")
    page.wait_for_selector("#removeSource", state="hidden")
    assert page.locator("#sources option").count() == 2
    page.select_option("#sources", source)
    assert page.inner_text("#createCode") == "Create pairing code"
    assert not page.input_value("#secret")
    folder = Path(home, "files", source, "Drawings", "Test")
    (folder / "0000-index").mkdir(parents=True)
    page.once("dialog", lambda dialog: dialog.accept())
    page.click("#removeSource")
    page.wait_for_selector("#issue")
    assert "empty" in page.inner_text("#issue") and folder.is_dir()
    (folder / "Part.pdf").write_bytes(b"fixture")
    page.click("#accountsTab")
    select("Customer B")
    tree = page.locator("#ruleTree")
    for label in ("Test source", "Drawings"):
        tree.locator(f'button[aria-label="{label}"]').click()
    assert not page.is_visible("#level")
    tree.get_by_text("Test", exact=True).click()
    page.wait_for_selector("#ruleTree .file")
    assert "0000-index" not in tree.inner_text()
    assert page.inner_text("#path") == "Test source / Drawings / Test"
    assert page.locator("#level input:visible").count() == 4
    page.check('#level input[value="3"]')
    page.wait_for_selector("#grants tr")
    tree.locator(".file").click()
    page.wait_for_selector('#ruleTree .file[aria-pressed="true"]')
    assert not page.is_visible('#level input[value="1"]')
    page.check('#level input[value="0"]')
    page.wait_for_selector("#grants tr:nth-child(2)")
    tree.locator('button[aria-label="Drawings"]').click()
    assert not page.is_visible("#level")
    page.locator("#grants button").filter(has_text="Part.pdf").click()
    page.wait_for_selector('#ruleTree .file[aria-pressed="true"]')
    assert page.is_checked('#level input[value="0"]')
    page.once("dialog", lambda dialog: dialog.accept())
    page.locator("#grants tr").filter(has_text="Part.pdf").locator("td:last-child button").click()
    page.wait_for_selector("#grants tr:nth-child(2)", state="detached")
    assert "write" in page.inner_text("#effective")
    page.click("#rename")
    page.fill("#renameInput", "Other")
    page.click("#adminCancel")
    page.click("#admin")
    select("Customer B")
    assert page.locator("#grants tr").count() == 0
    for cancel in ("#close", "Escape"):
        tree.get_by_text("Test source", exact=True).click()
        page.check('#level input[value="3"]')
        if cancel == "Escape":
            page.keyboard.press("Escape")
        else:
            page.click(cancel)
        page.click("#admin")
        select("Customer B")
        assert page.locator("#grants tr").count() == 0
    page.click("#rename")
    page.fill("#renameInput", "customer a")
    page.click("#adminOK")
    assert "already exists" in page.inner_text("#issue")
    page.fill("#renameInput", "Customer C")
    for label in ("Test source", "Drawings"):
        tree.locator(f'button[aria-label="{label}"]').click()
    tree.get_by_text("Test", exact=True).click()
    page.wait_for_selector("#ruleTree .file")
    page.check('#level input[value="3"]')
    page.wait_for_selector("#grants tr")
    tree.locator(".file").click()
    page.check('#level input[value="2"]')
    page.click("#adminOK")
    page.wait_for_selector("#manage", state="hidden")
    check_sync(page, folder, generated)
    assert page.request.get(page.url.split("/?")[0] + "/favicon.ico").headers["content-type"] == "image/x-icon"
    for name in ("10-CAD", "2-DOC", "3-BUSINESS"):
        (folder.parent.parent / name).mkdir()
    page.click("#refresh")
    page.locator("#tree .node button:first-child").first.click()
    page.wait_for_selector("#tree .branch .node:nth-child(4)")
    page.locator("#tree .node button:last-child").first.click()
    page.wait_for_selector("#rows tr:nth-child(4)")
    expected = ["2-DOC", "3-BUSINESS", "10-CAD", "Drawings"]
    assert page.locator("#tree .branch .node button:last-child").all_text_contents() == expected
    assert page.locator("#rows button").all_text_contents() == ["▸ " + name for name in expected]
    check_overview(page, folder, expected)
    # The server orders source IDs, whose order is unrelated to their labels.
    roots = [{"Dir": True, "Label": label, "Path": str(i), "Level": 2}
             for i, label in enumerate(["02-BUSINESS", "01-DOC", "03-CAD"])]
    page.route("**/api/list?*", lambda route: route.fulfill(json={"Items": roots}))
    page.reload()
    page.wait_for_selector("#rows tr:nth-child(3)")
    expected = ["01-DOC", "02-BUSINESS", "03-CAD"]
    assert page.locator("#tree .node button:last-child").all_text_contents() == expected
    assert page.locator("#rows button").all_text_contents() == ["▸ " + name for name in expected]
    page.click("#logout")
    page.wait_for_selector("#login")
    assert not page.inner_text("#users")


def check_overview(page, folder, expected):
    sheet = page.context.browser.new_page()
    sheet.set_content("<h1>PDF test sheet</h1>")
    pdf = sheet.pdf()
    sheet.close()
    (folder / "Part.pdf").write_bytes(pdf)
    (folder / "Other.dxf").write_bytes(b"fixture")
    assert page.locator(".tabs button").evaluate_all("bs=>bs.slice(0,2).map(b=>b.id)") == ["overviewTab", "filesTab"]
    assert page.is_visible("#files")
    page.locator("#filters input").first.fill("Draw")
    page.check("#rows input")
    page.click("#overviewTab")
    assert page.locator("#overview button").all_text_contents() == expected
    page.click("#filesTab")
    assert page.locator("#rows tr").count() == 1 and page.is_checked("#rows input")
    page.click("#overviewTab")
    page.locator("#overview").get_by_role("button", name="2-DOC", exact=True).click()
    page.wait_for_selector("#overview p")
    assert page.inner_text("#overview p") == page.text_content("#empty")
    page.locator("#crumbs button").nth(1).click()
    page.locator("#overview button", has_text="Drawings").click()
    page.locator("#overview button", has_text="Test").click()
    page.wait_for_selector("#overview a")
    assert page.locator("#overview a[download='Part.pdf']").count() == 1
    assert page.locator("#overview a[download='Other.dxf']").get_attribute("href").startswith("/file?")
    preview = page.locator('#overview a[href^="/pdf?"]').filter(has_text="Part.pdf")
    assert preview.locator("small").inner_text() == "PDF"
    assert preview.get_attribute("target") == "_blank"
    assert "noopener" in preview.get_attribute("rel")
    assert preview.get_attribute("download") is None
    original = page.url
    with page.expect_popup() as opened:
        preview.click()
    tab = opened.value
    tab.wait_for_url("**/pdf?*Part.pdf", wait_until="commit")
    assert page.url == original and tab.evaluate("window.opener === null")
    tab.wait_for_load_state()
    assert tab.evaluate("document.contentType") == "application/pdf"
    tab.locator('embed[type="application/pdf"]').wait_for(state="visible", timeout=5000)
    tab.close()
    with page.expect_download() as downloaded:
        page.locator("#overview a[download='Part.pdf']").click()
    assert downloaded.value.suggested_filename == "Part.pdf"
    assert Path(downloaded.value.path()).read_bytes() == pdf
    assert "0000-index" not in page.inner_text("#overview")
    assert page.get_attribute("#overviewTab", "aria-pressed") == "true"
    assert not page.is_visible("#files")
    node = page.locator("#tree .branch .branch .node.selected")
    assert node.evaluate("""row => {
        const line = getComputedStyle(row, "::before"), elbow = getComputedStyle(row, "::after");
        const arrow = row.parentElement.previousElementSibling.firstElementChild.getBoundingClientRect();
        return line.borderLeftWidth === "1px" && elbow.borderTopWidth === "1px"
            && Math.abs(row.getBoundingClientRect().left + parseFloat(line.left) - arrow.x - arrow.width/2) < 1;
    }""")
    page.locator('#tree [aria-label="Drawings"]').click()
    assert node.count() == 0
    page.locator('#tree [aria-label="Drawings"]').click()
    assert node.is_visible()
    with page.expect_response("**/api/list?*Test&lang=en"):
        page.click("#refresh")
    page.wait_for_selector("#overview a[download='Part.pdf']")
    page.click("#filesTab")
    page.wait_for_selector("#rows a[download='Part.pdf']")
    assert page.locator('#rows a[href^="/pdf?"]').first.get_attribute("target") == "_blank"
    assert page.locator("#rows :checked").count() == 0
    tree_brand = folder.parent / "0000-index"
    tree_brand.mkdir(exist_ok=True)
    (tree_brand / "logo.svg").write_text(
        '<svg xmlns="http://www.w3.org/2000/svg" width="300" height="70"><rect width="300" height="70" fill="green"/></svg>')
    # A Czech-only project uses a metadata heading, styles and a numbered image.
    index = folder / "0000-index"
    (index / "metadata.ini").write_text(
        "[Directory]\nLabel\\cs=Výkresy\nParameters=name, note\n"
        "[Parameters]\nname\\Label\\cs=Název\nname\\Label\\en=Name\n"
        "[Parts]\nPart.pdf\\name\\en=Wheel\nPart.pdf\\name\\cs=Kolo\nPart.pdf\\note=<b>raw</b>\n",
        encoding="utf-8")
    (index / "01.png").write_bytes(page.screenshot(clip={"x": 0, "y": 0, "width": 20, "height": 20}))
    (index / "logo-text.png").write_bytes((index / "01.png").read_bytes())
    (index / "index_cs.html").write_text("""
        <style>#nadpis { font-size: 30px }</style>
        <script>document.body.innerText="bad"</script>
        <div id="nadpis"></div><img data-name="01" onload="bad()">
        <table><tr><td>Test &lt;img&gt;</td></tr></table>
        <a href="https://example.invalid/">Link</a><iframe src="/"></iframe>
    """, encoding="utf-8")
    page.click("#overviewTab")
    page.click("#refresh")
    frame = page.frame_locator("#overview iframe")
    assert frame.locator("td").inner_text() == "Test <img>"
    icon = node.locator("img.symbol")
    icon.wait_for(state="visible")
    assert icon.evaluate("i => i.naturalWidth") == 20
    assert "Výkresy" in node.inner_text()
    logo = page.locator('#tree img.wordmark[alt="Drawings"]')
    logo.wait_for(state="visible")
    assert logo.evaluate("i => i.width <= 160 && i.height <= 30 && i.naturalWidth === 300")
    assert not page.locator("#tree svg").count()
    (tree_brand / "logo.svg").unlink()
    (index / "logo-text.png").unlink()
    assert frame.locator("#nadpis").inner_text() == "Výkresy"
    assert frame.locator("#nadpis").evaluate("n => getComputedStyle(n).fontSize") == "30px"
    assert frame.locator("img").evaluate("async n => {await n.decode();return n.naturalWidth}") == 20
    assert not frame.locator("script, iframe, [onload], a[href]").count()
    assert page.get_attribute("#overview iframe", "sandbox") == ""
    assert page.locator("#overview iframe").evaluate("f => f.contentDocument === null")
    assert page.locator("#overview iframe").evaluate("f => f.clientHeight > 250")
    viewport = page.viewport_size
    page.set_viewport_size({"width": 390, "height": 820})
    assert page.locator("#overview iframe").evaluate("f => f.clientHeight >= innerHeight / 2 && f.clientWidth <= innerWidth")
    page.set_viewport_size(viewport)
    target = "/".join([folder.parent.parent.name, "Drawings", "Test", "Part.pdf"])
    page.route("**/api/resolve", lambda route: route.fulfill(json={"Path": target, "Dir": False}), times=1)
    page.evaluate("location.hash='item=fixture'")
    page.wait_for_selector("#rows tr.linked a[download='Part.pdf']")
    assert page.get_attribute("#filesTab", "aria-pressed") == "true"
    page.evaluate("history.replaceState(null, '', location.pathname + location.search)")
    column = page.locator("#filters .parameter input").first
    assert column.get_attribute("aria-label") == "Name"
    row = page.locator("#rows tr").filter(has_text="Wheel")
    assert row.count() == 1 and "<b>raw</b>" in row.inner_text() and not row.locator("b").count()
    heading = page.locator("#files th.parameter button").first
    heading.click()
    assert heading.locator("..").get_attribute("aria-sort") == "ascending"
    heading.click()
    assert heading.locator("..").get_attribute("aria-sort") == "descending"
    column.fill("  whEEl  ")
    assert page.locator("#rows tr").count() == 1
    column.fill("absent")
    assert not page.locator("#rows tr").count()
    column.fill("")
    assert row.count() == 1
    choose_menu(page, "lang", "cs")
    page.wait_for_selector('#filters input[aria-label="Název"]')
    assert "Kolo" in page.inner_text("#rows")
    assert page.locator("#rows a[download='Part.pdf']").inner_text() == "Stáhnout"
    assert page.locator('#rows a[href^="/pdf?"]').first.get_attribute("title") == "Otevřít PDF na nové kartě"
    choose_menu(page, "lang", "en")
    page.wait_for_selector('#filters input[aria-label="Name"]')


def check_sync(admin, target, password):
    with admin.context.browser.new_page() as page, tempfile.TemporaryDirectory() as local:
        page.set_default_timeout(10000)
        page.goto(admin.url)
        # Only the descendant is readable. Ancestor labels and icons are navigational.
        for directory in (target.parent, target.parent.parent):
            index = directory / "0000-index"
            index.mkdir(exist_ok=True)
            (index / "logo-text.png").write_bytes(page.screenshot(clip={"x": 0, "y": 0, "width": 24, "height": 24}))
            label = "Drawings" if directory == target.parent else "Test source"
            translated = "Výkresy" if directory == target.parent else "Zdroj"
            (index / "metadata.ini").write_text(
                f"[Directory]\nLabel\\en={label}\nLabel\\cs={translated}\n", encoding="utf-8")
        page.fill("#loginName", "Customer C")
        page.fill("#loginPass", password)
        page.click("#login button")
        page.click("#overviewTab")
        page.wait_for_selector("#overview button")
        assert page.locator("#overview button").all_text_contents() == ["Test source"]
        page.click("#filesTab")
        for label in ("Test source", "Drawings", "Test"):
            assert not page.is_visible("#synchronize")
            page.locator("#rows").get_by_text("▸ " + label, exact=True).click()
        for label in ("Test source", "Drawings"):
            icon = page.locator(f'#tree button[title="{label}"] img.symbol')
            icon.wait_for(state="visible")
            assert icon.evaluate("i => i.naturalWidth") == 24
        choose_menu(page, "lang", "cs")
        page.wait_for_selector('#tree button[title="Výkresy"] img.symbol')
        assert page.locator("#crumbs button").all_text_contents()[1:3] == ["Zdroj", "Výkresy"]
        choose_menu(page, "lang", "en")
        page.wait_for_selector('#tree button[title="Drawings"] img.symbol')
        assert page.locator("#crumbs button").all_text_contents()[1:3] == ["Test source", "Drawings"]
        page.click("#synchronize")
        folder = Path(local, "Test")
        (folder / "Files").mkdir(parents=True)
        (folder / "Part.pdf").write_bytes(b"protected")
        (folder / "config.ini").write_bytes(b"local only")
        (folder / "Files" / "new.pdf").write_bytes(b"new")
        (folder / "Files" / "big.bin").write_bytes(b"x" * (8 * 1024 * 1024 + 1))
        (folder / "same.pdf").write_bytes(b"same")
        (target / "same.pdf").write_bytes(b"same")
        (folder / "replace.pdf").write_bytes(b"updated")
        (target / "replace.pdf").write_bytes(b"earlier")
        (target / "server.pdf").write_bytes(b"server only")
        page.set_input_files("#localFolder", folder)
        page.wait_for_selector("#comparison tr.different")
        assert not page.is_checked("#includeRoot")
        assert page.locator("#comparison .skipped").count() == 2
        assert page.locator("#comparison .identical").count() == 1
        assert page.locator("#comparison :checked").count() == 2
        page.click("#allChanges")
        assert page.locator("#comparison :checked").count() == 3
        page.once("dialog", lambda dialog: dialog.dismiss())
        page.click("#upload")
        assert not (target / "Files").exists()
        page.click("#selectNone")
        assert page.is_disabled("#upload")
        page.click("#newOnly")
        page.check("#comparison .different input")
        page.once("dialog", lambda dialog: dialog.accept())
        page.click("#upload")
        page.wait_for_selector("#comparison .uploaded")
        assert page.locator("#comparison .uploaded").count() == 3
        assert (target / "Files/new.pdf").read_bytes() == b"new"
        assert (target / "Files/big.bin").read_bytes() == (folder / "Files/big.bin").read_bytes()
        assert (target / "replace.pdf").read_bytes() == b"updated"
        assert (target / "server.pdf").read_bytes() == b"server only"
        assert (target / "Part.pdf").read_bytes() == b"fixture"
        assert not (target / "config.ini").exists()
        page.set_input_files("#localFolder", folder)
        page.wait_for_selector("#comparison .identical")
        assert page.locator("#comparison .identical").count() == 4
        assert page.is_disabled("#upload")
        page.set_input_files("#localFiles", {"name": "replace.pdf", "mimeType": "application/pdf", "buffer": b"next"})
        page.wait_for_selector("#comparison .different")
        page.click("#allChanges")
        (target / "replace.pdf").write_bytes(b"remote update")
        page.once("dialog", lambda dialog: dialog.accept())
        page.click("#upload")
        page.wait_for_selector("#syncError")
        assert "server state changed" in page.inner_text("#syncError")
        assert (target / "replace.pdf").read_bytes() == b"remote update"
        page.click("#syncCancel")


def run(binary, home):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        address = "127.0.0.1:" + str(sock.getsockname()[1])
    env = dict(os.environ, STORAGE_ADDR=address, STORAGE_HOME=home, STORAGE_LOCAL_HTTP="1")
    password = secrets.token_urlsafe(24)
    subprocess.run([binary, "init"], env=env, input=password.encode(), check=True)
    server = subprocess.Popen([binary], env=env)
    try:
        url = "http://" + address + "/?lang=en"
        for _ in range(50):
            try:
                with urllib.request.urlopen(url, timeout=1):
                    break
            except OSError:
                if server.poll() is not None:
                    raise
                time.sleep(0.1)
        with sync_playwright() as pw:
            browser = pw.chromium.launch(channel=os.getenv("BROWSER_CHANNEL"))
            check_saved_accounts(browser, url)
            check_appearance(browser, url, password)
            page = browser.new_page()
            page.add_init_script("""document.addEventListener("DOMContentLoaded", () => {
                document.getElementById("loginName").value = "autofilled";
                document.getElementById("loginPass").value = "fixture-only";
            })""")
            page.goto(url)
            check_users(page, password, home)
            browser.close()
    finally:
        if server.poll() is None:
            server.terminate()
        server.wait(timeout=5)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as home:
        run(str(Path(sys.argv[1]).resolve()), home)
