(function () {
  if (window.__zimaPasswordManagerInitialized)
    return;
  window.__zimaPasswordManagerInitialized = true;

  if (!/^https?:$/.test(window.location.protocol))
    return;

  function isUsableInput(input) {
    return !!input && !input.disabled && !input.readOnly;
  }

  function looksLikeUsernameInput(input) {
    if (!isUsableInput(input))
      return false;

    var type = (input.type || 'text').toLowerCase();
    return type === 'text' || type === 'email' || type === 'tel';
  }

  function resolvedActionUrl(form) {
    try {
      return new URL(form.getAttribute('action') || window.location.href, window.location.href).href;
    } catch (error) {
      return window.location.href;
    }
  }

  function actionOrigin(url) {
    try {
      return new URL(url).origin;
    } catch (error) {
      return '';
    }
  }

  function actionPath(url) {
    try {
      return new URL(url).pathname || '/';
    } catch (error) {
      return '/';
    }
  }

  function createRequestId() {
    return String(Date.now()) + ':' + Math.random();
  }

  function setInputValue(input, value) {
    if (!input)
      return;

    var prototype = Object.getPrototypeOf(input);
    var descriptor = Object.getOwnPropertyDescriptor(prototype, 'value');
    if (descriptor && descriptor.set)
      descriptor.set.call(input, value);
    else
      input.value = value;

    input.dispatchEvent(new Event('input', { bubbles: true }));
    input.dispatchEvent(new Event('change', { bubbles: true }));
  }

  function withInternalUpdate(state, callback) {
    state.internalUpdate = true;
    try {
      callback();
    } finally {
      state.internalUpdate = false;
    }
  }

  function pickPasswordInput(form) {
    var passwordInputs = Array.from(form.querySelectorAll('input[type="password"]')).filter(isUsableInput);
    if (passwordInputs.length !== 1)
      return null;

    var passwordInput = passwordInputs[0];
    var autocomplete = (passwordInput.getAttribute('autocomplete') || '').toLowerCase();
    if (autocomplete.indexOf('new-password') !== -1)
      return null;

    return passwordInput;
  }

  function pickUsernameInput(form, passwordInput) {
    var inputs = Array.from(form.querySelectorAll('input'));
    var passwordIndex = inputs.indexOf(passwordInput);

    for (var i = passwordIndex - 1; i >= 0; --i) {
      if (looksLikeUsernameInput(inputs[i]))
        return inputs[i];
    }

    for (var j = 0; j < inputs.length; ++j) {
      if (inputs[j] !== passwordInput && looksLikeUsernameInput(inputs[j]))
        return inputs[j];
    }

    return null;
  }

  function buildAutofillRequest(state) {
    var actionUrl = resolvedActionUrl(state.form);
    return {
      requestId: state.requestId,
      pageUrl: window.location.href,
      origin: window.location.origin,
      actionUrl: actionUrl,
      actionOrigin: actionOrigin(actionUrl),
      actionPath: actionPath(actionUrl),
      usernameFieldName: state.usernameInput.name || '',
      usernameFieldId: state.usernameInput.id || '',
      passwordFieldName: state.passwordInput.name || '',
      passwordFieldId: state.passwordInput.id || '',
      username: state.usernameInput.value || ''
    };
  }

  function hasSavedUsername(state, username) {
    return !!username && state.availableUsernames.indexOf(username) !== -1;
  }

  function removePendingRequest(state) {
    if (!state.requestId)
      return;

    delete state.pendingRequests[state.requestId];
    state.requestId = '';
  }

  function requestAutofill(state) {
    removePendingRequest(state);
    state.requestId = createRequestId();
    state.pendingRequests[state.requestId] = state;
    var request = buildAutofillRequest(state);
    state.requestedUsername = request.username;
    state.bridge.requestAutofill(request);
  }

  function currentChooserValue(state) {
    var currentUsername = state.usernameInput.value || '';
    if (hasSavedUsername(state, currentUsername))
      return currentUsername;

    if (hasSavedUsername(state, state.activeUsername))
      return state.activeUsername;

    return '';
  }

  function syncChooserSelection(state) {
    if (!state.chooserList)
      return;

    var selected = currentChooserValue(state);
    Array.from(state.chooserList.children).forEach(function (button) {
      var active = button.textContent === selected;
      button.setAttribute('aria-pressed', String(active));
      button.style.backgroundColor = active ? '#24d3f7' : 'transparent';
      button.style.color = active ? '#081b23' : 'inherit';
      button.style.borderColor = active ? '#24d3f7' : 'currentColor';
    });
  }

  function clearAutofilledPassword(state) {
    withInternalUpdate(state, function () {
      setInputValue(state.passwordInput, '');
    });
    state.activeUsername = '';
    state.passwordAutofilled = false;
    state.passwordEditedByUser = false;
    syncChooserSelection(state);
  }

  function refreshAccountChooser(state) {
    if (state.availableUsernames.length <= 1) {
      if (state.chooserHost)
        state.chooserHost.remove();
      state.chooserHost = state.chooserTitle = state.chooserList = null;
      return;
    }

    // Keep choices inside the page. A native select opens a separate
    // WebEngine popup that can be mis-sized on mixed-DPI displays.
    if (!state.chooserHost) {
      var host = document.createElement('div');
      Object.assign(host.style, { display: 'block', marginTop: '0.75rem', maxWidth: '100%' });
      var shadow = host.attachShadow({ mode: 'closed' });
      var title = document.createElement('div');
      Object.assign(title.style, { font: 'inherit', fontSize: '0.9em', marginBottom: '0.35rem' });
      var list = document.createElement('div');
      list.setAttribute('role', 'group');
      Object.assign(list.style, {
        display: 'flex', flexDirection: 'column', gap: '0.4rem', maxHeight: 'clamp(5rem, 34dvh, 24rem)',
        overflow: 'auto', padding: '2px'
      });
      shadow.append(title, list);
      state.form.appendChild(host);
      state.chooserHost = host;
      state.chooserTitle = title;
      state.chooserList = list;
    }

    var choices = state.chooserList;
    state.chooserTitle.textContent = state.savedAccountsLabel;
    choices.setAttribute('aria-label', state.chooseAccountLabel);
    // Retain keyboard focus when a keychain reply refreshes the same list.
    if (choices.children.length !== state.availableUsernames.length ||
        state.availableUsernames.some(function (name, i) { return choices.children[i].textContent !== name; })) {
      choices.replaceChildren();
      state.availableUsernames.forEach(function (username) {
        var button = document.createElement('button');
        button.type = 'button';
        button.textContent = username;
        button.title = state.chooseAccountLabel;
        Object.assign(button.style, {
          font: 'inherit', padding: '0.3rem 0.65rem', border: '1px solid', borderRadius: '4px',
          cursor: 'pointer', flexShrink: '0', textAlign: 'start', maxWidth: '100%', overflowWrap: 'anywhere'
        });
        button.addEventListener('click', function () {
          if (state.internalUpdate)
            return;
          if (state.usernameInput.value !== username || state.activeUsername !== username)
            clearAutofilledPassword(state);
          state.passwordEditedByUser = false;
          withInternalUpdate(state, function () {
            setInputValue(state.usernameInput, username);
          });
          syncChooserSelection(state);
          requestAutofill(state);
        });
        choices.appendChild(button);
      });
    }
    syncChooserSelection(state);
  }

  function handleUsernameEdited(state) {
    if (state.internalUpdate)
      return;

    var currentUsername = state.usernameInput.value || '';
    if (state.activeUsername && currentUsername !== state.activeUsername) {
      if (state.passwordAutofilled && !state.passwordEditedByUser)
        clearAutofilledPassword(state);
      else
        state.activeUsername = '';
    }

    syncChooserSelection(state);

    if (hasSavedUsername(state, currentUsername) && currentUsername !== state.activeUsername)
      requestAutofill(state);
  }

  function handlePasswordEdited(state) {
    if (state.internalUpdate)
      return;

    state.passwordAutofilled = false;
    state.passwordEditedByUser = true;
  }

  function bindForm(form, bridge, pendingRequests) {
    if (form.__zimaState)
      return;

    var passwordInput = pickPasswordInput(form);
    if (!passwordInput)
      return;

    var usernameInput = pickUsernameInput(form, passwordInput);
    if (!usernameInput)
      return;

    var state = {
      requestId: '',
      bridge: bridge,
      pendingRequests: pendingRequests,
      form: form,
      usernameInput: usernameInput,
      passwordInput: passwordInput,
      availableUsernames: [],
      activeUsername: '',
      passwordAutofilled: false,
      passwordEditedByUser: false,
      internalUpdate: false,
      savedAccountsLabel: '',
      chooseAccountLabel: '',
      requestedUsername: '',
      chooserHost: null,
      chooserTitle: null,
      chooserList: null
    };

    form.__zimaState = state;

    form.addEventListener('submit', function () {
      var actionUrl = resolvedActionUrl(form);
      bridge.formSubmitted({
        pageUrl: window.location.href,
        origin: window.location.origin,
        actionUrl: actionUrl,
        actionOrigin: actionOrigin(actionUrl),
        actionPath: actionPath(actionUrl),
        usernameFieldName: usernameInput.name || '',
        usernameFieldId: usernameInput.id || '',
        passwordFieldName: passwordInput.name || '',
        passwordFieldId: passwordInput.id || '',
        username: usernameInput.value || '',
        password: passwordInput.value || ''
      });
    }, true);

    usernameInput.addEventListener('input', function () {
      handleUsernameEdited(state);
    });
    usernameInput.addEventListener('change', function () {
      handleUsernameEdited(state);
    });
    passwordInput.addEventListener('input', function () {
      handlePasswordEdited(state);
    });
    passwordInput.addEventListener('change', function () {
      handlePasswordEdited(state);
    });

    requestAutofill(state);
  }

  function handleAutofillReady(payload, pendingRequests) {
    if (!payload || !payload.requestId)
      return;

    var state = pendingRequests[payload.requestId];
    delete pendingRequests[payload.requestId];
    if (!state || state.requestId !== payload.requestId)
      return;

    state.requestId = '';

    state.availableUsernames = Array.isArray(payload.availableUsernames)
      ? payload.availableUsernames.filter(function (username) {
        return typeof username === 'string' && username.length > 0;
      }).sort(new Intl.Collator(undefined, { sensitivity: 'accent' }).compare)
      : [];
    state.savedAccountsLabel = payload.savedAccountsLabel || '';
    state.chooseAccountLabel = payload.chooseAccountLabel || '';
    refreshAccountChooser(state);

    // A reply may arrive after the user edits the form or switches accounts.
    if (state.usernameInput.value !== state.requestedUsername || state.passwordEditedByUser)
      return;

    var hasFilledCredential = typeof payload.username === 'string'
      && payload.username !== ''
      && typeof payload.password === 'string'
      && payload.password !== '';
    if (hasFilledCredential) {
      withInternalUpdate(state, function () {
        setInputValue(state.usernameInput, payload.username);
        setInputValue(state.passwordInput, payload.password);
      });
      state.activeUsername = payload.username;
      state.passwordAutofilled = true;
      state.passwordEditedByUser = false;
      syncChooserSelection(state);
      return;
    }

    var currentUsername = state.usernameInput.value || '';
    if (!hasSavedUsername(state, currentUsername)) {
      if (state.passwordAutofilled && !state.passwordEditedByUser)
        clearAutofilledPassword(state);
      else
        state.activeUsername = '';
    }

    syncChooserSelection(state);
  }

  function scanDocument(bridge, pendingRequests) {
    Array.from(document.forms || []).forEach(function (form) {
      bindForm(form, bridge, pendingRequests);
    });
  }

  function initialize(channel) {
    var bridge = channel.objects.zimaPasswordManager;
    if (!bridge)
      return;

    var pendingRequests = {};

    bridge.autofillReady.connect(function (payload) {
      handleAutofillReady(payload, pendingRequests);
    });

    var scheduleScan = (function () {
      var timer = 0;
      return function () {
        clearTimeout(timer);
        timer = setTimeout(function () {
          scanDocument(bridge, pendingRequests);
        }, 100);
      };
    })();

    scanDocument(bridge, pendingRequests);

    new MutationObserver(scheduleScan).observe(document.documentElement, {
      childList: true,
      subtree: true
    });

    new MutationObserver(function (records) {
      // Single-page sites such as STORAGE reuse the sign-in form after logout.
      // Restoring an ancestor and resetting the inputs need not fire input events.
      var restored = new Set();
      for (var record of records) {
        if (record.target.hidden)
          continue;
        for (var form of document.forms) {
          var state = form.__zimaState;
          if (!state || !record.target.contains(form) || form.closest('[hidden]') ||
              pickPasswordInput(form) !== state.passwordInput ||
              pickUsernameInput(form, state.passwordInput) !== state.usernameInput)
            continue;
          restored.add(state);
        }
      }
      restored.forEach(function (state) {
        if (!state.passwordInput.value) {
          state.passwordEditedByUser = false;
          state.passwordAutofilled = false;
          state.activeUsername = '';
        }
        requestAutofill(state);
      });
    }).observe(document.documentElement, {
      attributeFilter: ['hidden'],
      subtree: true
    });
  }

  if (typeof qt === 'undefined' || !qt.webChannelTransport)
    return;

  new QWebChannel(qt.webChannelTransport, initialize);
})();
