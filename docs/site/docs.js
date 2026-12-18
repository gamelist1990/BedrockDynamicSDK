// Everything remains readable without JavaScript, including both quickstarts.
const picker = document.querySelector(".language-picker");
if (picker) {
  const recipes = [...document.querySelectorAll(".recipe")];
  const select = (hash) => {
    const target = hash === "#cpp-build" ? "#cpp-build" : "#ts-build";
    for (const link of picker.querySelectorAll("a")) {
      if (link.hash === target) link.setAttribute("aria-current", "location");
      else link.removeAttribute("aria-current");
    }
    for (const recipe of recipes) recipe.hidden = "#" + recipe.id !== target;
  };
  select(location.hash);
  // Change visibility before the browser follows a fragment to a hidden recipe.
  picker.addEventListener("click", (event) => {
    const link = event.target.closest("a");
    if (link && !event.ctrlKey && !event.metaKey && !event.shiftKey) select(link.hash);
  });
  window.addEventListener("hashchange", () => {
    if (recipes.some((recipe) => "#" + recipe.id === location.hash)) {
      select(location.hash);
      document.getElementById(location.hash.slice(1)).scrollIntoView();
    }
  });
}

for (const copy of document.querySelectorAll(".copy")) {
  const code = copy.closest(".snippet").querySelector("code");
  const message = copy.querySelector("span");
  let timer;
  copy.hidden = false;
  copy.addEventListener("click", async () => {
    try {
      await navigator.clipboard.writeText(code.textContent);
      message.textContent = "コピー済み";
    } catch {
      // Insecure local preview or permission denied: select, never claim success.
      const range = document.createRange();
      range.selectNodeContents(code);
      const selection = window.getSelection();
      selection.removeAllRanges();
      selection.addRange(range);
      message.textContent = "選択しました";
    }
    clearTimeout(timer);
    timer = setTimeout(() => { message.textContent = "コピー"; }, 2400);
  });
}

const menu = document.querySelector(".site-menu");
document.addEventListener("click", (event) => {
  if (!menu.contains(event.target) || event.target.closest("a")) menu.open = false;
});
const search = document.querySelector("#search");
const opener = document.querySelector(".search-open");
if (typeof search.showModal === "function") {
  const query = search.querySelector("input");
  const status = search.querySelector('[role="status"]');
  const normalize = (value) => value.normalize("NFKC").toLowerCase().trim();
  const index = [...search.querySelectorAll(".results a")].map((link) => ({
    link, text: normalize(link.textContent + " " + link.dataset.terms),
  }));

  function filter() {
    const terms = normalize(query.value).split(/\s+/);
    let count = 0;
    for (const item of index) {
      item.link.hidden = !terms.every((term) => item.text.includes(term));
      if (!item.link.hidden) count++;
    }
    status.textContent = count ? count + " 件の項目" : "該当なし。別の API 名や操作名を試してください。";
    search.querySelector(".results").scrollTop = 0;
  }

  function openSearch() {
    menu.open = false;
    search.showModal();
    filter();
    query.select();
  }

  opener.hidden = false;
  opener.addEventListener("click", openSearch);
  query.addEventListener("input", filter);
  query.addEventListener("keydown", (event) => {
    if (event.isComposing || event.key !== "Enter") return;
    event.preventDefault();
    search.querySelector(".results a:not([hidden])")?.click();
  });
  search.addEventListener("click", (event) => {
    if (event.target.closest("a") || event.target === search) search.close();
  });
  document.addEventListener("keydown", (event) => {
    if (event.key === "Escape" && menu.open) {
      menu.open = false;
      menu.querySelector("summary").focus();
    }
    if (event.key !== "/" || event.ctrlKey || event.metaKey || event.altKey ||
        event.isComposing || search.open || event.target.matches("input, textarea, [contenteditable]")) return;
    event.preventDefault();
    openSearch();
  });
}
