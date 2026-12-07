const byId = (id) => document.getElementById(id);

function text(value, fallback = "—") {
  return value === undefined || value === null || value === "" ? fallback : String(value);
}

function clockTime(minutes) {
  const value = Number(minutes);
  if (!Number.isInteger(value) || value < 0) return text(minutes);
  return `${String(Math.floor(value / 60) % 24).padStart(2, "0")}:${String(value % 60).padStart(2, "0")}`;
}

function setOptions(select, rows, valueKey, labelFn) {
  const selected = select.value;
  select.replaceChildren();
  for (const row of rows) {
    const option = document.createElement("option");
    option.value = row[valueKey];
    option.textContent = labelFn(row);
    select.append(option);
  }
  if (rows.some((row) => row[valueKey] === selected)) select.value = selected;
}

function renderFlights(flights) {
  byId("flight-count").textContent = flights.length;
  byId("flight-total").textContent = `${flights.length} flight${flights.length === 1 ? "" : "s"}`;
  const body = byId("flights-body");
  body.replaceChildren();
  if (!flights.length) {
    const row = body.insertRow();
    const cell = row.insertCell();
    cell.colSpan = 5;
    cell.className = "empty";
    cell.textContent = "No flights received from the flight owner.";
    return;
  }
  for (const flight of flights) {
    const row = body.insertRow();
    const flightCell = row.insertCell();
    const flightId = document.createElement("strong");
    flightId.textContent = text(flight.id);
    const passengers = document.createElement("small");
    passengers.textContent = `${text(flight.pax)} passengers`;
    flightCell.append(flightId, passengers);
    row.insertCell().textContent = clockTime(flight.sched_min);
    const delay = document.createElement("span");
    delay.className = "delay-value";
    delay.textContent = `${text(flight.delay_min)} min`;
    row.insertCell().append(delay);
    const gate = document.createElement("span");
    gate.className = "gate-code";
    gate.textContent = text(flight.gate);
    row.insertCell().append(gate);
    const status = row.insertCell();
    const badge = document.createElement("span");
    badge.className = `status-badge ${String(flight.status || "").toLowerCase().replace(/[^a-z0-9_-]/g, "")}`;
    badge.textContent = text(flight.status, "UNKNOWN");
    status.append(badge);
  }
}

function renderGates(gates) {
  const free = gates.filter((gate) => String(gate.state).toUpperCase() === "FREE").length;
  byId("gate-count").textContent = `${free} / ${gates.length}`;
  byId("gate-detail").textContent = `${gates.length - free} occupied or unavailable`;
  byId("gate-total").textContent = `${gates.length} gate${gates.length === 1 ? "" : "s"}`;
  const list = byId("gates-list");
  list.replaceChildren();
  if (!gates.length) {
    list.innerHTML = '<p class="empty">No gates received from the decision owner.</p>';
    return;
  }
  for (const gate of gates) {
    const row = document.createElement("div");
    row.className = "gate-row";
    const main = document.createElement("div");
    main.className = "gate-main";
    const code = document.createElement("strong");
    code.textContent = text(gate.id);
    const details = document.createElement("span");
    details.textContent = `${text(gate.terminal, "Terminal —")} · ${text(gate.walk_min, "—")} min walk`;
    main.append(code, details);
    const state = document.createElement("span");
    const normalized = String(gate.state || "UNKNOWN").toLowerCase();
    state.className = `status-badge ${normalized.replace(/[^a-z0-9_-]/g, "")}`;
    state.textContent = `${text(gate.state, "UNKNOWN")}${gate.flight ? ` · ${gate.flight}` : ""}`;
    row.append(main, state);
    list.append(row);
  }
}

function renderDecisions(decisions) {
  byId("decision-total").textContent = `${decisions.length} recent`;
  const list = byId("decisions-list");
  list.replaceChildren();
  if (!decisions.length) {
    list.innerHTML = '<p class="empty">Decisions will appear here as the system processes events.</p>';
    return;
  }
  for (const event of decisions.slice(0, 5)) {
    const payload = event.payload || {};
    const row = document.createElement("div");
    row.className = "activity-row";
    const icon = document.createElement("span");
    icon.className = "activity-icon";
    icon.textContent = "✓";
    const detail = document.createElement("div");
    detail.className = "activity-detail";
    const title = document.createElement("strong");
    title.textContent = `${text(payload.flight)} · ${text(payload.action)}`;
    const subtitle = document.createElement("span");
    subtitle.textContent = `Gate ${text(payload.gate)} · ${text(payload.source, "unknown source")}`;
    detail.append(title, subtitle);
    const timing = document.createElement("div");
    timing.className = "activity-timing";
    const time = document.createElement("strong");
    const e2e = Number(payload.e2e_ms);
    time.textContent = Number.isFinite(e2e) && e2e >= 0 ? `${e2e.toFixed(2)} ms` : "—";
    const received = document.createElement("span");
    received.textContent = text(event.received_at);
    timing.append(time, received);
    row.append(icon, detail, timing);
    list.append(row);
  }
}

function renderEvents(events) {
  const list = byId("events-list");
  list.replaceChildren();
  if (!events.length) {
    list.innerHTML = '<p class="empty">Waiting for events…</p>';
    return;
  }
  for (const event of events.slice(0, 8)) {
    const row = document.createElement("div");
    row.className = "event-row";
    const name = document.createElement("strong");
    name.textContent = text(event.type);
    const detail = document.createElement("span");
    const payload = event.payload || {};
    detail.textContent = Object.entries(payload).map(([key, value]) => `${key}: ${value}`).join(" · ") || text(event.origin);
    const time = document.createElement("time");
    time.textContent = text(event.received_at);
    row.append(name, detail, time);
    list.append(row);
  }
}

function render(data) {
  const flights = data.flights || [];
  const gates = data.gates || [];
  renderFlights(flights);
  renderGates(gates);
  renderDecisions(data.decisions || []);
  renderEvents(data.events || []);
  setOptions(byId("delay-flight"), flights, "id", (flight) => `${flight.id} · ${flight.status || "UNKNOWN"}`);
  setOptions(byId("down-gate"), gates, "id", (gate) => `${gate.id} · ${gate.state || "UNKNOWN"}`);
  byId("queue-count").textContent = data.queue_people === null ? "—" : data.queue_people;
  byId("average-e2e").textContent = data.average_e2e_ms === null ? "—" : `${data.average_e2e_ms} ms`;
  byId("last-event").textContent = data.last_event_at || "Waiting for node data";
  byId("connection-dot").classList.toggle("connected", Boolean(data.broker_connected));
  byId("connection-label").textContent = data.broker_connected ? "Broker connected" : "Broker disconnected";
}

async function refresh() {
  try {
    const response = await fetch("/api/state", { cache: "no-store" });
    if (!response.ok) throw new Error(`State request failed (${response.status})`);
    render(await response.json());
  } catch {
    byId("connection-dot").classList.remove("connected");
    byId("connection-label").textContent = "Dashboard connection error";
  }
}

async function sendEvent(type, payload) {
  const message = byId("form-message");
  message.textContent = "Sending event…";
  message.className = "form-message";
  try {
    const response = await fetch("/api/events", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ type, payload }),
    });
    const result = await response.json();
    if (!response.ok) throw new Error(result.error || `Event rejected (${response.status})`);
    message.textContent = `${type} accepted by the dashboard and sent to the broker.`;
    message.className = "form-message success";
    await refresh();
  } catch (error) {
    message.textContent = error.message;
    message.className = "form-message error";
  }
}

byId("delay-form").addEventListener("submit", (event) => {
  event.preventDefault();
  sendEvent("DELAY_REPORTED", {
    flight: byId("delay-flight").value,
    delay_min: Number(byId("delay-minutes").value),
  });
});
byId("gate-form").addEventListener("submit", (event) => {
  event.preventDefault();
  sendEvent("GATE_DOWN", { gate: byId("down-gate").value });
});
byId("queue-form").addEventListener("submit", (event) => {
  event.preventDefault();
  sendEvent("QUEUE_UPDATE", { people: Number(byId("queue-people").value) });
});

refresh();
window.setInterval(refresh, 1000);
