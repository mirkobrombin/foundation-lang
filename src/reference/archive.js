import { ArchiveLabel, FindChapters, JumpToWorkload } from './archive.fn';

const chapters = document.querySelectorAll('.article-copy h3[id]');
const outline = document.querySelector('.article-outline');
let contents;
let matches;

export function clearChapters(groupHidden) {
    contents.hidden = groupHidden;
    matches.replaceChildren();
}

export function addChapter(index) {
    const heading = chapters[index];
    const item = document.createElement('li');
    const link = document.createElement('a');
    link.href = '#' + heading.id;
    link.textContent = heading.textContent;
    item.append(link);
    matches.append(item);
}

export function jump(hash) {
    location.hash = hash;
}

if (chapters.length && outline) {
    const input = document.createElement('input');
    input.type = 'search';
    input.placeholder = ArchiveLabel(document.documentElement.lang);
    input.setAttribute('aria-label', input.placeholder);
    matches = document.createElement('ul');
    contents = outline.querySelector('ul');
    outline.prepend(input, matches);
    input.addEventListener('input', () => FindChapters(input.value));
}

const workloads = document.querySelectorAll('.workload');
if (workloads.length) {
    const picker = document.createElement('select');
    picker.setAttribute('aria-label', 'Jump to workload');
    picker.append(new Option('Jump to workload', ''));
    for (const workload of workloads) {
        picker.append(new Option(workload.querySelector('h2').textContent || workload.id, workload.id));
    }
    picker.addEventListener('change', () => JumpToWorkload(picker.value));
    document.querySelector('.benchmark-archive').after(picker);
}
