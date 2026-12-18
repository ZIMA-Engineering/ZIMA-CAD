"""Exercise the embedded admin UI with a disposable loopback server and Playwright."""

import os
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request

from playwright.sync_api import sync_playwright


def check_users(page, password, home):
    page.wait_for_function("document.querySelector('.brand img').naturalWidth > 0")
    page.fill("#loginName", "admin")
    page.fill("#loginPass", password)
    page.click("#login button")
    page.click("#admin")
    page.wait_for_selector("#users tr")
    assert page.get_by_role("button", name="Close", exact=True).is_visible()
    assert "STORAGE" not in page.inner_text("header")
    assert "STORAGE" in page.text_content("#home")
    assert not page.is_visible("#pair")
    assert not page.is_visible("#accountDetail")

    def select(name):
        page.locator("#users").get_by_role("button", name=name, exact=True).click()
        assert page.inner_text("#accountName") == name

    for name in ("Customer A", "Customer B"):
        page.click("#addUser")
        page.fill("#username", name)
        page.check("#generate")
        page.click("#save")
        page.wait_for_selector("#passwordOutput #secret")
        assert page.inner_text("#accountName") == name
        assert page.input_value("#secret")
        assert page.input_value("#secret") not in page.inner_text("#users")

    select("Customer A")
    assert not page.input_value("#secret")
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
    assert not page.is_visible("#grant")
    tree.get_by_text("Test", exact=True).click()
    page.wait_for_selector("#ruleTree .file")
    assert "0000-index" not in tree.inner_text()
    assert page.inner_text("#path") == "Test source / Drawings / Test"
    page.click("#grant")
    page.wait_for_selector("#grants tr")
    tree.locator(".file").click()
    page.wait_for_selector('#ruleTree .file[aria-pressed="true"]')
    assert page.locator('#level option[value="1"]').evaluate("option => option.disabled")
    page.select_option("#level", "0")
    page.click("#grant")
    page.wait_for_selector("#grants tr:nth-child(2)")
    tree.locator('button[aria-label="Drawings"]').click()
    assert not page.is_visible("#grant")
    page.locator("#grants button").filter(has_text="Part.pdf").click()
    page.wait_for_selector('#ruleTree .file[aria-pressed="true"]')
    assert page.input_value("#level") == "0"
    page.once("dialog", lambda dialog: dialog.accept())
    page.locator("#grants tr").filter(has_text="Part.pdf").locator("td:last-child button").click()
    page.wait_for_selector("#grants tr:nth-child(2)", state="detached")
    assert page.input_value("#level") == "2"
    page.click("#close")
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
            page = browser.new_page()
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
