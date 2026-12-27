import { colors, coord, drawBoard, winningPath } from "./board.js";

const $ = id => document.getElementById(id);
const board = $("board");
const game = { size: 13, ms: 500, human: 0, moves: [], auto: true, numbered: false };
const results = new Map();
const undone = [];
let review = null;
let request = null;
let playable = false;

try {
    const saved = sessionStorage.getItem("abeille");
    if (saved) Object.assign(game, JSON.parse(saved));
} catch { /* The game also works when storage is disabled. */ }

for (let n = 2; n <= 26; ++n) {
    for (const id of ["size", "new-size"]) $(id).add(new Option(`${n} × ${n}`, n));
}
for (const ms of [100, 250, 500, 1000, 2000, 3000, 5000]) {
    const label = ms < 1000 ? ms + " ms" : ms / 1000 + " s";
    for (const id of ["time", "new-time"]) $(id).add(new Option(label, ms));
}

function showPlayer(id, side) {
    $(id + "-stone").className = "stone " + colors[side];
    $(id + "-goal").innerHTML = `<svg class="${side ? "vertical" : ""}"><use href="#arrow"/></svg>` +
        (side ? "Top to bottom" : "Left to right");
}

function showHistory() {
    const { moves, size } = game;
    const current = review ?? moves.length;
    $("count").textContent = review === null ? moves.length : current + " / " + moves.length;
    $("empty").hidden = moves.length > 0;
    $("copy-log").disabled = moves.length === 0;
    const list = $("history-list");
    list.innerHTML = moves.map((p, i) => {
        const name = coord(p, size);
        return (i % 2 ? "" : `<span>${i/2 + 1}.</span>`) +
            `<button data-ply="${i+1}" title="View after ${name}" ${current === i+1 ? 'aria-current="step"' : ""}>
               <i class="stone ${colors[i%2]}"></i>${name}
            </button>`;
    }).join("");
    const active = list.querySelector("[aria-current]");
    if (active) {
        const top = active.getBoundingClientRect().top - list.getBoundingClientRect().top;
        if (top < 0 || top + active.offsetHeight > list.clientHeight)
            list.scrollTop += top - list.clientHeight / 2;
    }
}

const percent = score => (score * 100).toFixed(1) + "%";
const count = n => n.toLocaleString("en-US");
function analysis(data, side, message = "", winner = null) {
    const top = data?.moves[0];
    const black = winner !== null ? 1 - winner : !top ? null : side ? 1 - top.score : top.score;
    $("black-score").textContent = black === null ? "—" : percent(black);
    $("white-score").textContent = black === null ? "—" : percent(1 - black);
    document.querySelector(".meter div").style.width = percent(black ?? .5);
    $("nodes").textContent = data ? count(data.nodes) : "—";
    $("playouts").textContent = data ? count(data.playouts) : "—";
    $("elapsed").textContent = data ? data.ms + " ms" : "—";
    $("candidate-label").textContent = data && playable && side !== game.human ? "Bot choices" : "Top moves";
    if (!data) {
        $("moves").innerHTML = `<div class="placeholder ${request ? "pending" : ""}">${message}</div>`;
        return;
    }
    const canPlay = playable && side === game.human;
    $("moves").innerHTML = data.moves.map(move => `
        <button class="row" data-pos="${move.pos}" ${canPlay ? "" : "disabled"}>
            <span><i class="stone ${colors[side]}"></i>${coord(move.pos, game.size)}</span>
            <span>${percent(move.score)}</span><span>${count(move.visits)}</span>
        </button>`).join("");
}

function cancelSearch() {
    request?.abort();
    request = null;
    $("moves").removeAttribute("aria-busy");
}

async function search(moves, botTurn) {
    const {size, ms} = game;
    const ply = moves.length;
    const cached = results.get(ply);
    if (cached && !botTurn) return analysis(cached, ply%2);
    const controller = new AbortController();
    request = controller;
    $("moves").setAttribute("aria-busy", "true");
    const waiting = setTimeout(() => {
        if (request === controller) analysis(null, ply%2, "Preparing " + size + " × " + size + " engine…");
    }, ms + 650);
    // Keep Abeille's evaluation visible until our analysis of the reply is ready.
    const previous = results.get(ply-1);
    if (playable && previous) analysis(previous, 1-ply%2);
    else analysis(null, ply%2, "Analyzing position…");
    try {
        let data = cached;
        if (!data) {
            const response = await fetch("/api/search", {
                method: "POST",
                headers: {"Content-Type": "application/json"},
                body: JSON.stringify({size, ms, moves}),
                signal: controller.signal,
            });
            if (!response.ok) throw new Error("Engine returned " + response.status);
            data = await response.json();
        }
        if (controller.signal.aborted) return;
        results.set(ply, data);
        request = null;
        if (botTurn) {
            game.moves.push(data.moves[0].pos);
            update();
        } else analysis(data, ply%2);
    } catch (error) {
        if (controller.signal.aborted) return;
        console.error(error);
        request = null;
        $("error").hidden = false;
        if (botTurn) $("status").textContent = "Bot paused";
        analysis(null, ply%2, "Analysis unavailable");
    } finally {
        if (!request) $("moves").removeAttribute("aria-busy");
        clearTimeout(waiting);
    }
}

function saveGame() {
    try { sessionStorage.setItem("abeille", JSON.stringify(game)); } catch {}
}

function update() {
    cancelSearch();
    saveGame();
    const {size, human, auto, numbered} = game;
    const moves = review === null ? game.moves : game.moves.slice(0, review);
    const side = moves.length % 2;
    const path = winningPath(moves, size);
    const finished = path.length > 0;
    const botTurn = !finished && review === null && side !== human;
    playable = !finished && review === null && !botTurn;
    $("size").value = size;
    $("time").value = game.ms;
    $("auto").checked = auto;
    $("numbered").checked = numbered;
    $("error").hidden = true;
    $("undo").disabled = game.moves.length <= human || review !== null;
    $("redo").disabled = !undone.length || review !== null;
    showPlayer("your", human);
    showPlayer("bot", 1-human);
    $("status").classList.toggle("busy", botTurn);
    if (review !== null) $("status").innerHTML = '<button id="live">Back to game</button>';
    else if (finished) $("status").textContent = side !== human ? "You win!" : "Abeille wins";
    else $("status").textContent = botTurn ? "Thinking…" : "Your turn";

    drawBoard(board, size, moves, path, playable, numbered);
    showHistory();
    if (finished) {
        analysis(null, side, "Game over", 1-side);
    } else if (botTurn || auto || review !== null) {
        search(moves, botTurn);
    } else if (results.has(moves.length-1)) {
        analysis(results.get(moves.length-1), 1-side);
    } else {
        analysis(null, side, '<button id="analyze">Analyze position</button>');
    }
}

function play(p) {
    if (!playable || game.moves.includes(p)) return;
    undone.length = 0;
    for (const ply of results.keys()) {
        if (ply > game.moves.length) results.delete(ply);
    }
    game.moves.push(p);
    update();
}

board.addEventListener("click", e => {
    const cell = e.target.closest(".cell.empty");
    if (cell) play(+cell.dataset.pos);
});
board.addEventListener("keydown", e => {
    const cell = e.target.closest(".cell");
    if (!cell || !playable) return;
    const p = +cell.dataset.pos;
    const directions = {ArrowLeft: -1, ArrowRight: 1, ArrowUp: -game.size, ArrowDown: game.size};
    if (e.key === "Enter" || e.key === " ") {
        e.preventDefault();
        play(p);
    } else if (e.key in directions) {
        e.preventDefault();
        if (e.key === "ArrowLeft" && p % game.size === 0) return;
        if (e.key === "ArrowRight" && p % game.size === game.size - 1) return;
        const next = board.querySelector(`[data-pos="${p + directions[e.key]}"]`);
        if (next) {
            cell.setAttribute("tabindex", "-1");
            next.setAttribute("tabindex", "0");
            next.focus();
        }
    }
});

$("moves").onclick = e => {
    const choice = e.target.closest("button[data-pos]:enabled");
    if (choice) play(+choice.dataset.pos);
    if (e.target.id === "analyze") search(game.moves, false);
};
function highlight(e) {
    board.querySelector(".suggest")?.classList.remove("suggest");
    const choice = e.target.closest("button[data-pos]:enabled");
    if (choice) board.querySelector(`[data-pos="${choice.dataset.pos}"]`)?.classList.add("suggest");
}
$("moves").onmouseover = $("moves").onfocusin = highlight;
$("moves").onmouseleave = $("moves").onfocusout = () => board.querySelector(".suggest")?.classList.remove("suggest");

$("undo").onclick = () => {
    // Undo the human move together with its reply, if the bot has played it.
    const n = game.moves.length % 2 === game.human ? 2 : 1;
    undone.push(game.moves.splice(-n));
    update();
};
$("redo").onclick = () => {
    game.moves.push(...undone.pop());
    update();
};
$("history-list").onclick = e => {
    const move = e.target.closest("button");
    if (!move) return;
    const ply = +move.dataset.ply;
    review = ply === game.moves.length || ply === review ? null : ply;
    update();
};
$("status").onclick = () => {
    if (review !== null) {
        review = null;
        update();
    }
};
$("copy-log").onclick = async () => {
    const text = game.moves.map(p => coord(p, game.size).toLowerCase()).join(" ");
    try {
        await navigator.clipboard.writeText(text);
        const icon = $("copy-log").querySelector("use");
        icon.setAttribute("href", "#tick");
        setTimeout(() => icon.setAttribute("href", "#copy"), 1300);
    } catch { window.prompt("Copy moves", text); }
};
$("focus").onclick = () => {
    const expanded = document.body.classList.toggle("focus");
    $("focus").title = expanded ? "Show analysis" : "Expand board";
    $("focus").setAttribute("aria-label", $("focus").title);
    $("focus").querySelector("use").setAttribute("href", expanded ? "#shrink" : "#expand");
};
document.addEventListener("keydown", e => {
    if (document.querySelector("dialog[open]")) return;
    if (e.key === "Escape") {
        if (review !== null) $("live").click();
        else if (document.body.classList.contains("focus")) $("focus").click();
    }
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "z") {
        e.preventDefault();
        $(e.shiftKey ? "redo" : "undo").click();
    }
});

function setup(size) {
    $("new-size").value = size;
    $("new-time").value = game.ms;
    $("new-match").elements.side.value = game.human;
    $("replace").hidden = !game.moves.length;
    $("setup").showModal();
}
function start(size, ms, human) {
    Object.assign(game, {size, ms, human, moves: []});
    review = null;
    undone.length = 0;
    results.clear();
    update();
}
$("new").onclick = () => setup(game.size);
$("new-match").onsubmit = e => {
    e.preventDefault();
    $("setup").close();
    start(+$("new-size").value, +$("new-time").value, +e.target.elements.side.value);
};
$("size").onchange = e => {
    const size = +e.target.value;
    if (!game.moves.length) start(size, game.ms, game.human);
    else {
        e.target.value = game.size;
        setup(size);
    }
};
$("time").onchange = e => {
    game.ms = +e.target.value;
    results.clear();
    update();
};
$("auto").onchange = e => {
    game.auto = e.target.checked;
    if (playable) update();
    else saveGame();
};
$("numbered").onchange = e => {
    game.numbered = e.target.checked;
    saveGame();
    const moves = game.moves.slice(0, review ?? game.moves.length);
    drawBoard(board, game.size, moves, winningPath(moves, game.size), playable, game.numbered);
};
$("retry").onclick = update;
$("rules").onclick = () => $("instructions").showModal();
for (const close of document.querySelectorAll(".close"))
    close.onclick = () => close.closest("dialog").close();

update();
