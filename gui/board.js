export const colors = ["black", "white"];
export const coord = (p, n) => String.fromCharCode(65 + Math.floor(p / n)) + (p % n + 1);

// Only the player who just moved can have made a connection.
export function winningPath(moves, size) {
    if (moves.length < 2 * size - 1) return [];
    const side = (moves.length - 1) % 2;
    const stones = new Set(moves.filter((_, i) => i % 2 === side));
    const axis = p => side ? Math.floor(p / size) : p % size;
    const queue = [...stones].filter(p => axis(p) === 0);
    const parent = new Map(queue.map(p => [p, null]));
    for (const p of queue) {
        if (axis(p) === size - 1) {
            const path = [];
            for (let i = p; i !== null; i = parent.get(i)) path.push(i);
            return path;
        }
        const col = p % size;
        const neighbors = [p - size, p + size];
        if (col > 0) neighbors.push(p - 1, p + size - 1);
        if (col < size - 1) neighbors.push(p + 1, p - size + 1);
        for (const next of neighbors) {
            if (stones.has(next) && !parent.has(next)) {
                parent.set(next, p);
                queue.push(next);
            }
        }
    }
    return [];
}

const materials = `
<defs>
  <linearGradient id="wood" x2=".28" y2="1">
    <stop stop-color="#f8d48e"/><stop offset="1" stop-color="#e7ac55"/>
  </linearGradient>
  <linearGradient id="rail-light" x2=".06" y2="1">
    <stop stop-color="#fffefb"/><stop offset="1" stop-color="#d8d6ce"/>
  </linearGradient>
  <linearGradient id="rail-dark" x2=".3" y2="1">
    <stop stop-color="#393a40"/><stop offset="1" stop-color="#101115"/>
  </linearGradient>
  <radialGradient id="disc-black" cx=".35" cy=".21" r=".82">
    <stop stop-color="#55575e"/><stop offset=".45" stop-color="#26272c"/>
    <stop offset=".9" stop-color="#090a0d"/><stop offset="1" stop-color="#16161a"/>
  </radialGradient>
  <radialGradient id="disc-white" cx=".35" cy=".21" r=".82">
    <stop stop-color="white"/><stop offset=".5" stop-color="#f8f6f1"/>
    <stop offset=".92" stop-color="#c5c2bc"/><stop offset="1" stop-color="#d5d3cf"/>
  </radialGradient>
  <path id="tile" d="M-1.6-25.9Q0-26.9 1.6-25.9L21.6-14.4Q23.2-13.4 23.2-11.5V11.5Q23.2 13.4 21.6 14.4L1.6 25.9Q0 26.9-1.6 25.9L-21.6 14.4Q-23.2 13.4-23.2 11.5V-11.5Q-23.2-13.4-21.6-14.4Z"/>
  <g id="disc">
    <ellipse rx="20" ry="19.6" cy="3" fill="#35190d" opacity=".38"/>
    <circle r="19.5" stroke="#382208" stroke-opacity=".35"/>
    <path d="M-16-9Q-10-19 1-18" fill="none" stroke="white" opacity=".22" stroke-linecap="round"/>
  </g>
</defs>`;

export function drawBoard(svg, size, moves, path, playable, numbered) {
    // Pointy hexes, with each row shifted to the right by half a cell.
    const width = 48, step = Math.sqrt(3) * width / 2, end = size - 1;
    const point = (r, c) => [width * (c + r / 2), step * r];
    const center = p => point(Math.floor(p / size), p % size);
    const [maxX, maxY] = point(end, end);
    const corners = d => [point(-d, -d), point(-d, end+d), point(end+d, end+d), point(end+d, -d)];
    const rim = corners(.96), inner = corners(.7);
    svg.setAttribute("viewBox", `-94 -76 ${maxX + 188} ${maxY + 155}`);
    svg.classList.toggle("playable", playable);
    const layers = [materials, `
        <polygon points="${rim.join(" ")}" fill="#151316" stroke="#111114" stroke-width="8" stroke-linejoin="round" transform="translate(0 6)"/>
        <polygon points="${rim.join(" ")}" fill="#855022" stroke="#8e7c5e" stroke-width="3" stroke-linejoin="round"/>`];
    for (let i = 0; i < 4; i++) {
        const j = (i + 1) % 4;
        const edge = [rim[i], rim[j], inner[j], inner[i]];
        layers.push(`<polygon points="${edge.join(" ")}" fill="url(#rail-${i % 2 ? "dark" : "light"})" stroke="#1b1512" stroke-width="1"/>`);
    }
    const label = (x, y, text) => `<text class="coord" font-size="${Math.max(9, size * 1.16)}" x="${x}" y="${y}">${text}</text>`;
    for (let i = 0; i < size; i++) {
        const letter = String.fromCharCode(65+i);
        layers.push(label(i*width-16, -58, i+1), label((i+end/2)*width+16, maxY+63, i+1),
            label(i*width/2-68, i*step, letter), label((i/2+end)*width+68, i*step, letter));
    }

    const order = new Map(moves.map((p, i) => [p, i]));
    const cells = [], pieces = [];
    let focusable = true;
    for (let p = 0; p < size*size; ++p) {
        const i = order.get(p), empty = i === undefined;
        const color = colors[(empty ? moves.length : i) % 2];
        const transform = `translate(${center(p)})`;
        const tab = playable && empty && focusable;
        if (tab) focusable = false;
        cells.push(`<g transform="${transform}" class="cell${empty ? " empty" : ""}" data-pos="${p}"
            role="button" aria-label="${coord(p, size)}, ${empty ? "empty" : color}"
            aria-disabled="${!playable || !empty}" tabindex="${tab ? 0 : -1}">
            <use class="tile" href="#tile" fill="url(#wood)"/>
            <path d="M-22-12.5 0-25.5 22-12.5" stroke="#ffe2a7" stroke-width="1.25" fill="none" pointer-events="none"/>
            ${empty && playable ? `<use class="preview" href="#disc" fill="url(#disc-${color})"/>` : ""}
        </g>`);
        if (empty) continue;

        const last = i === moves.length - 1;
        const mark = numbered
            ? `<text font-size="${i < 99 ? 16 : 13}" font-weight="700" fill="${i % 2 ? "#111" : "white"}" text-anchor="middle" dominant-baseline="central">${i+1}</text>`
            : last ? '<circle r="5" fill="#ffbf3c" stroke="#916619" stroke-width=".7"/>' : "";
        pieces.push(`<g class="piece" transform="${transform}"><g class="${last ? "last" : ""}">
            <use href="#disc" fill="url(#disc-${color})"/>
            ${last && numbered || path.includes(p) ? '<circle r="20" fill="none" stroke="#ffd04c" stroke-width="2.6"/>' : ""}
            ${mark}</g></g>`);
    }
    const chain = path.length ? `<polyline points="${path.map(center).join(" ")}" stroke="#ffda50" fill="none" stroke-width="10" pointer-events="none"/>` : "";
    svg.innerHTML = layers.join("") + cells.join("") + chain + pieces.join("");
}
