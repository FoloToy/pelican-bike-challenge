'use strict';

const get = id => document.getElementById(id);
const images = location.hostname.endsWith('github.io')
    ? 'https://raw.githubusercontent.com/FoloToy/pelican-bike-challenge/main/assets/images/pelican/'
    : '../assets/images/pelican/';
const columns = ['fps', 'heap', 'merged_bytes'];
const notes = {
    fps: '按三个窗口的帧率中位数排序，越高越好。',
    heap: '按运行期间最小可用内部堆排序，越多越好。',
    merged_bytes: '按可从 0x0 写入的合并固件大小排序，越小越好。'
};
const reviews = {pass: '通过', fail: '未通过', pending: '待确认'};
let current = board.rows[0];
let playing = !matchMedia('(prefers-reduced-motion: reduce)').matches;

function el(tag, text) {
    const e = document.createElement(tag);
    if (text !== undefined) e.textContent = text;
    return e;
}

function artwork() {
    get('play').textContent = playing ? '暂停预览' : '播放预览';
    get('art').alt = current.model + ' × ' + current.harness + ' 的骑行作品';
    get('art').src = images + current.id + (playing ? '.gif' : '.png');
}

function inspect(run) {
    current = run;
    for (const tr of get('rows').children) {
        const active = tr.dataset.result === run.id;
        tr.classList.toggle('chosen', active);
        tr.querySelector('button').setAttribute('aria-pressed', String(active));
    }
    get('plate').textContent = run.protocol === 'baseline' ? '首测作品 / BASELINE' : '参赛作品 / V1';
    get('author').textContent = run.model + ' × ' + run.harness;
    get('run').textContent = run.harness + ' 的实测记录';
    get('meta').textContent = run.date + ' · ' + (run.snapshot || '未记录模型快照') + ' · ' +
        (run.harness_version || '工具版本未记录');
    get('source').href = run.source;
    get('raw').href = 'benchmark/results/' + run.id + '.json';
    const plot = get('plot');
    plot.replaceChildren();
    const limit = Math.max(50, Math.ceil(run.high / 10) * 10);
    run.samples.forEach((sample, i) => {
        const line = el('div');
        line.className = 'window';
        const track = el('div');
        track.className = 'track';
        const bar = el('div');
        bar.className = 'bar';
        bar.style.width = (sample.fps / limit * 100) + '%';
        track.append(bar);
        line.append(el('span', (i * 10) + '–' + ((i + 1) * 10) + ' 秒'), track,
            el('b', sample.fps.toFixed(1) + ' FPS'), el('span', '超时 ' + sample.late + ' 次'));
        plot.append(line);
    });
    get('description').textContent = '中位数 ' + run.fps.toFixed(1) + ' FPS，累计超时 ' + run.late +
        ' 次。画面' + reviews[run.visual_review] + '，按键' + reviews[run.controls_review] + '。';
    artwork();
}

function render() {
    const key = get('sort').value;
    const sign = key === 'merged_bytes' ? 1 : -1;
    const rows = [...board.rows].sort((a, b) => sign * (a[key] - b[key]) || a.id.localeCompare(b.id));
    const body = get('rows');
    body.replaceChildren();
    document.querySelectorAll('th[data-key]').forEach(h => {
        h.classList.toggle('selected', h.dataset.key === key);
        h.setAttribute('aria-sort', h.dataset.key !== key ? 'none' : sign > 0 ? 'ascending' : 'descending');
    });
    let pos = 1;
    rows.forEach((r, i) => {
        if (i && r[key] !== rows[i - 1][key]) pos = i + 1;
        const tr = el('tr');
        tr.dataset.result = r.id;
        const name = el('td');
        const button = el('button', r.model);
        button.append(el('span', r.harness + (r.protocol === 'baseline' ? ' · 基线' : '')));
        name.append(button);
        tr.append(el('td', pos), name);
        for (const column of columns) {
            const td = el('td', (column === 'fps' ? r.fps : r[column] / 1024).toFixed(1));
            if (column === key) td.className = 'selected';
            tr.append(td);
        }
        tr.addEventListener('click', () => inspect(r));
        body.append(tr);
    });
    get('hint').textContent = notes[key] + (rows.length === 1
        ? '目前只有一份真机记录，暂不能比较模型优劣。' : '选择作品查看样本。');
    if (board.pending.length) get('pending').replaceChildren(el('strong', '待测 Harness'), board.pending.join('　/　'));
    inspect(current);
}
get('play').addEventListener('click', () => { playing = !playing; artwork(); });
get('sort').addEventListener('change', render);
render();
