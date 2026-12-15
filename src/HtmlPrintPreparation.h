#pragma once

// Async function body evaluated in the renderer's isolated scripting world.
inline constexpr char htmlPrintPreparation[] = R"JS(
        function withinBudget() {
            const resources = performance.getEntriesByType('resource');
            const navigation = performance.getEntriesByType('navigation')[0];
            return resources.length <= countLimit && (navigation?.decodedBodySize || 0) <= fileLimit
                && resources.reduce((total, item) => total + (item.decodedBodySize || 0), 0) <= byteLimit;
        }

        // Trigger viewport-driven image loaders without chasing an infinite feed.
        if (dynamicPage && (chromium || webPage)) {
            const root = document.scrollingElement || document.documentElement;
            const step = Math.max(1, Math.floor(innerHeight * 0.85));
            const end = Math.min(root.scrollHeight - innerHeight, step * 48);
            const deadline = performance.now() + 3500;
            for (let y = 0; y < end && performance.now() < deadline; y += step) {
                window.scrollTo({top: Math.min(y + step, end), behavior: 'instant'});
                await new Promise(resolve => setTimeout(resolve, 40));
            }
            window.scrollTo({top: 0, behavior: 'instant'});
        }
        if (dynamicPage) {
            await new Promise(resolve => {
                let idle, limit;
                const done = () => {
                    observer.disconnect();
                    clearTimeout(idle);
                    clearTimeout(limit);
                    resolve();
                };
                const changed = () => { clearTimeout(idle); idle = setTimeout(done, 650); };
                const observer = new MutationObserver(changed);
                observer.observe(document, {childList: true, subtree: true, characterData: true});
                limit = setTimeout(done, 3000);
                changed();
            });
        }

        if (webPage) {
            // Use the screen layout. Pagination rules and deferred offscreen
            // sections must not split or obscure a continuous page.
            const style = document.createElement('style');
            style.textContent = ':root { scrollbar-width:none !important; } :root::-webkit-scrollbar { display:none !important; }'
                + (chromium ? '@page { size: auto !important; margin: 0 !important; }'
                    + '* { break-before:auto !important; break-after:auto !important; break-inside:auto !important; }' : '')
                + (!backgrounds ? '* { background-color:transparent !important; background-image:none !important; }' : '');
            document.head.append(style);
            if (CSS.supports('content-visibility', 'auto')) {
                const deferred = Array.from(document.querySelectorAll('*')).filter(
                    element => getComputedStyle(element).contentVisibility === 'auto');
                for (const element of deferred)
                    element.style.setProperty('content-visibility', 'visible', 'important');
            }
            window.scrollTo({top: 0, left: 0, behavior: 'instant'});
        }
        await Promise.all(Array.from(document.images, image => {
            image.loading = 'eager';
            // Chromium can defer decode() indefinitely in a hidden native window.
            // Its print compositor decodes the fetched pixels during printing.
            if (!chromium) return image.decode().catch(() => {});
            if (image.complete) return;
            return new Promise(resolve => {
                const done = () => {
                    image.removeEventListener('load', done);
                    image.removeEventListener('error', done);
                    resolve();
                };
                image.addEventListener('load', done);
                image.addEventListener('error', done);
            });
        }));
        await document.fonts.ready;

        // Offscreen WebKit can leave entrance effects at opacity zero indefinitely.
        for (const animation of document.getAnimations()) {
            if (!(animation instanceof CSSAnimation || animation instanceof CSSTransition)) continue;
            if (animation.playState !== 'running' || animation.playbackRate === 0) continue;
            if (Number.isFinite(animation.effect?.getComputedTiming().endTime)) animation.finish();
        }

        if (webPage) {
            // Avoid the paged-mode grid and navigation rewrites. Include horizontal
            // overflow, but do not pad short documents to the viewport height.
            const root = document.documentElement;
            const body = document.body;
            if (chromium) {
                // Chromium recalculates vh against the full PDF sheet. Resolve explicit
                // lengths at screen size first, leaving auto and percentage sizes fluid.
                const lengths = [];
                for (const element of document.querySelectorAll('*')) {
                    const style = element.computedStyleMap();
                    for (const prop of ['height', 'min-height', 'max-height']) {
                        const value = style.get(prop);
                        if (value?.unit === 'px' && value.value > 0)
                            lengths.push([element, prop, value.toString()]);
                    }
                }
                for (const [element, prop, value] of lengths)
                    element.style.setProperty(prop, value, 'important');
            }
            const width = Math.max(innerWidth, root.scrollWidth, body.scrollWidth);
            let height = root.scrollHeight;
            if (height <= innerHeight) {
                // The root scroll height includes the viewport even on short pages.
                // Positioned footers may extend below the body's flow box.
                height = Math.max(1, root.getBoundingClientRect().bottom, body.scrollHeight,
                    body.getBoundingClientRect().bottom + (parseFloat(getComputedStyle(body).marginBottom) || 0));
                for (const element of body.querySelectorAll('*')) {
                    const box = element.getBoundingClientRect();
                    if (box.bottom > height && box.width && box.height && box.bottom <= innerHeight
                        && getComputedStyle(element).visibility === 'visible')
                        height = box.bottom;
                }
            }
            return withinBudget() ? {width, height:Math.ceil(height)} : false;
        }

        if (website) {
            // Keep only visible site landmarks. Do not reveal collapsed menus or article headers.
            const top = 'header, [role=banner], nav, [role=navigation]';
            const bottom = 'footer, [role=contentinfo]';
            const links = new Set();
            for (const item of document.querySelectorAll(top + ', ' + bottom)) {
                if (item.closest('article, aside, main, section, [hidden]')) continue;
                const style = getComputedStyle(item);
                if (!item.getClientRects().length || style.visibility !== 'visible' || style.opacity === '0') continue;
                const footer = item.matches(bottom);
                if (footer && style.position === 'fixed') continue;
                item.style.setProperty('display', style.display, 'important');
                item.style.setProperty('break-inside', 'avoid');
                // A print rule can hide a logo or contact link independently
                // of its landmark. Preserve the visible path to each one.
                if (chromium) {
                    for (const child of item.querySelectorAll('a[href], img, svg')) {
                        if (!child.getClientRects().length || getComputedStyle(child).visibility !== 'visible') continue;
                        for (let part = child; part !== item; part = part.parentElement) {
                            part.style.setProperty('display', getComputedStyle(part).display, 'important');
                        }
                    }
                }
                if (footer) continue;

                // Keep pinned navigation in the flow once, above the first page's content.
                if (style.position === 'fixed' || style.position === 'sticky') {
                    item.style.setProperty('position', 'relative', 'important');
                    item.style.setProperty('inset', 'auto', 'important');
                }
                for (const link of item.querySelectorAll('a[href]')) links.add(link);
            }
            for (const link of links) {
                if (!link.getClientRects().length) continue;
                const style = getComputedStyle(link);
                link.style.setProperty('display', style.display, 'important');
                link.style.setProperty('text-decoration-line', style.textDecorationLine, 'important');
            }
        }

        // WebKit can slice a CSS grid through its cells even when every card
        // requests break-inside:avoid. Give the print engine one block per row.
        // WebView2's viewport is exactly one printable sheet at the print scale.
        const sheetHeight = chromium ? innerHeight : Infinity;
        const candidates = new Set();
        for (const image of document.images) {
            for (let p = image.parentElement; p && p !== document.body && !candidates.has(p); p = p.parentElement)
                candidates.add(p);
        }
        for (const section of document.querySelectorAll('section')) candidates.add(section);
        for (const grid of candidates) {
            const style = getComputedStyle(grid);
            if (style.display !== 'grid' || style.gridAutoFlow !== 'row'
                || style.gridTemplateAreas !== 'none' || style.breakInside !== 'auto') continue;
            const tracks = style.gridTemplateColumns.split(' ');
            if (tracks.length < 2 || !tracks.every(track => track.endsWith('px'))) continue;
            const cards = Array.from(grid.children);
            if (cards.length < 2) continue;
            if (cards.length <= tracks.length) {
                // Keep adjacent image/text sections together when the preceding rows move.
                if (!chromium || grid.getBoundingClientRect().height <= sheetHeight)
                    grid.style.breakInside = 'avoid';
                continue;
            }

            // Only reorganize regular auto-placed image cards. Preserve explicit
            // placement, spanning cells, author page breaks and mixed content.
            if (Array.from(grid.childNodes).some(n => n.nodeType === Node.TEXT_NODE && n.data.trim())) continue;
            if (!cards.every(card => {
                if (!card.querySelector('img') || !card.getClientRects().length) return false;
                const cell = getComputedStyle(card);
                return cell.order === '0' && cell.gridRow === 'auto' && cell.gridColumn === 'auto'
                    && cell.position !== 'absolute' && cell.position !== 'fixed'
                    && cell.breakBefore === 'auto' && cell.breakAfter === 'auto';
            })) continue;

            const gap = style.rowGap;
            // Measure before moving any children. An oversized row must be able
            // to start on the current page and continue onto the next sheet.
            const heights = chromium ? cards.map(card => card.getBoundingClientRect().height) : [];
            const rows = document.createDocumentFragment();
            for (let i = 0; i < cards.length; i += tracks.length) {
                const row = document.createElement('div');
                row.style.cssText = 'display:grid;grid-template-columns:inherit;column-gap:inherit;'
                    + 'align-items:inherit;justify-items:inherit';
                if (!chromium || heights.slice(i, i + tracks.length).every(height => height <= sheetHeight))
                    row.style.breakInside = 'avoid';
                if (i) row.style.marginBlockStart = gap;
                row.append(...cards.slice(i, i + tracks.length));
                rows.append(row);
            }
            grid.style.setProperty('display', 'block', 'important');
            grid.append(rows);
        }

        // Standalone figures and cards can also occur outside a regular grid.
        if (chromium) {
            const blocks = new Set();
            for (const image of document.images) {
                const block = image.closest('figure, article, .product, .product-card, [itemtype$="/Product"]');
                if (block) blocks.add(block);
            }
            for (const block of blocks) {
                if (getComputedStyle(block).breakInside === 'auto' && block.getBoundingClientRect().height <= sheetHeight)
                    block.style.breakInside = 'avoid';
            }
        }

        return withinBudget();
    )JS";
