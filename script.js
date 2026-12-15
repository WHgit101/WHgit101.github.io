/**
 * PARK WON-HO (WHgit101) PORTFOLIO JAVASCRIPT
 * Interactive Canvas, Terminal Simulator, Filterable Skills & Projects, Theme Switcher
 */

document.addEventListener('DOMContentLoaded', () => {
  initTheme();
  initHeroCanvas();
  initTypingEffect();
  initSkills();
  initProjects();
  initTerminal();
  initContact();
  initNavigation();
});

/* ==========================================================================
   1. Theme Management (Dark / Light)
   ========================================================================== */
function initTheme() {
  const themeToggle = document.getElementById('themeToggle');
  const htmlEl = document.documentElement;
  const currentTheme = localStorage.getItem('theme') || 'dark';

  setTheme(currentTheme);

  if (themeToggle) {
    themeToggle.addEventListener('click', () => {
      const activeTheme = htmlEl.getAttribute('data-theme') === 'light' ? 'dark' : 'light';
      setTheme(activeTheme);
      showToast(activeTheme === 'dark' ? '다크 모드로 전환되었습니다.' : '라이트 모드로 전환되었습니다.', 'info');
    });
  }

  function setTheme(theme) {
    htmlEl.setAttribute('data-theme', theme);
    localStorage.setItem('theme', theme);
    if (themeToggle) {
      themeToggle.innerHTML = theme === 'light' 
        ? '<i class="fa-solid fa-sun" style="color: #f59e0b;"></i>' 
        : '<i class="fa-solid fa-moon"></i>';
    }
  }
}

/* ==========================================================================
   2. Hero Canvas - Interactive Constellation / Tech Nodes
   ========================================================================== */
function initHeroCanvas() {
  const canvas = document.getElementById('heroCanvas');
  if (!canvas) return;
  const ctx = canvas.getContext('2d');

  let width, height;
  let particles = [];
  const particleCount = 65;
  const maxDistance = 140;
  const mouse = { x: null, y: null, radius: 150 };

  function resize() {
    width = canvas.width = window.innerWidth;
    height = canvas.height = window.innerHeight;
  }

  window.addEventListener('resize', resize);
  resize();

  window.addEventListener('mousemove', (e) => {
    const rect = canvas.getBoundingClientRect();
    mouse.x = e.clientX - rect.left;
    mouse.y = e.clientY - rect.top;
  });

  window.addEventListener('mouseleave', () => {
    mouse.x = null;
    mouse.y = null;
  });

  class Particle {
    constructor() {
      this.x = Math.random() * width;
      this.y = Math.random() * height;
      this.vx = (Math.random() - 0.5) * 0.9;
      this.vy = (Math.random() - 0.5) * 0.9;
      this.size = Math.random() * 2.2 + 1;
      this.baseColor = Math.random() > 0.4 ? 'rgba(56, 189, 248, ' : 'rgba(99, 102, 241, ';
    }

    update() {
      this.x += this.vx;
      this.y += this.vy;

      if (this.x < 0 || this.x > width) this.vx *= -1;
      if (this.y < 0 || this.y > height) this.vy *= -1;

      // Mouse interaction
      if (mouse.x !== null && mouse.y !== null) {
        const dx = mouse.x - this.x;
        const dy = mouse.y - this.y;
        const dist = Math.sqrt(dx * dx + dy * dy);
        if (dist < mouse.radius) {
          const force = (mouse.radius - dist) / mouse.radius;
          this.x -= (dx / dist) * force * 3;
          this.y -= (dy / dist) * force * 3;
        }
      }
    }

    draw() {
      ctx.beginPath();
      ctx.arc(this.x, this.y, this.size, 0, Math.PI * 2);
      ctx.fillStyle = this.baseColor + '0.7)';
      ctx.fill();
    }
  }

  for (let i = 0; i < particleCount; i++) {
    particles.push(new Particle());
  }

  function animate() {
    ctx.clearRect(0, 0, width, height);

    // Draw connecting lines
    for (let i = 0; i < particles.length; i++) {
      particles[i].update();
      particles[i].draw();

      for (let j = i + 1; j < particles.length; j++) {
        const dx = particles[i].x - particles[j].x;
        const dy = particles[i].y - particles[j].y;
        const dist = Math.sqrt(dx * dx + dy * dy);

        if (dist < maxDistance) {
          const opacity = (1 - dist / maxDistance) * 0.25;
          ctx.beginPath();
          ctx.strokeStyle = `rgba(56, 189, 248, ${opacity})`;
          ctx.lineWidth = 1;
          ctx.moveTo(particles[i].x, particles[i].y);
          ctx.lineTo(particles[j].x, particles[j].y);
          ctx.stroke();
        }
      }
    }

    requestAnimationFrame(animate);
  }

  animate();
}

/* ==========================================================================
   3. Typing Effect
   ========================================================================== */
function initTypingEffect() {
  const el = document.getElementById('typingText');
  if (!el) return;

  const messages = [
    "탄탄한 CS 기본기와 끈기 있는 문제 해결력으로 가치를 창출합니다.",
    "자료구조와 알고리즘의 본질을 고민하는 소프트웨어 엔지니어입니다.",
    "복잡한 문제를 작은 단위로 명쾌하게 풀어내는 것을 즐깁니다.",
    "지속적으로 학습하고, 배운 지식을 코드로 증명해 나갑니다."
  ];

  let msgIndex = 0;
  let charIndex = 0;
  let isDeleting = false;
  let delay = 90;

  function typeLoop() {
    const currentMsg = messages[msgIndex];

    if (!isDeleting) {
      el.textContent = currentMsg.substring(0, charIndex + 1);
      charIndex++;
      if (charIndex === currentMsg.length) {
        isDeleting = true;
        delay = 2400; // Pause at end of sentence
      } else {
        delay = 60 + Math.random() * 40;
      }
    } else {
      el.textContent = currentMsg.substring(0, charIndex - 1);
      charIndex--;
      if (charIndex === 0) {
        isDeleting = false;
        msgIndex = (msgIndex + 1) % messages.length;
        delay = 500; // Pause before typing new sentence
      } else {
        delay = 30;
      }
    }

    setTimeout(typeLoop, delay);
  }

  typeLoop();
}

/* ==========================================================================
   4. Skills Data & Dynamic Filter
   ========================================================================== */
const skillsData = [
  {
    name: 'C / C++',
    category: 'languages',
    icon: 'fa-solid fa-code',
    tag: 'Core CS Language',
    level: 85,
    desc: '포인터, 메모리 할당, STL 자료구조 및 객체지향 프로그래밍 구현'
  },
  {
    name: 'Python',
    category: 'languages',
    icon: 'fa-brands fa-python',
    tag: 'Scripting & Algo',
    level: 90,
    desc: '알고리즘 문제 해결(PS), 데이터 처리 및 백엔드 스크립팅'
  },
  {
    name: 'JavaScript / TypeScript',
    category: 'languages',
    icon: 'fa-brands fa-js',
    tag: 'Modern Web',
    level: 85,
    desc: 'ES6+ 비동기 처리(Promise/Async), DOM 제어 및 타입 안전성'
  },
  {
    name: 'Java',
    category: 'languages',
    icon: 'fa-brands fa-java',
    tag: 'OOP Foundation',
    level: 80,
    desc: '객체지향 설계 원칙(SOLID), 컬렉션 프레임워크 및 JVM 구조'
  },
  {
    name: 'React.js',
    category: 'web',
    icon: 'fa-brands fa-react',
    tag: 'Frontend Library',
    level: 80,
    desc: '컴포넌트 생명주기, Hooks, 상태 관리 및 반응형 SPA 구축'
  },
  {
    name: 'Node.js & Express',
    category: 'web',
    icon: 'fa-brands fa-node-js',
    tag: 'Backend Runtime',
    level: 80,
    desc: 'RESTful API 서버 개발, 미들웨어 파이프라인 및 비동기 I/O'
  },
  {
    name: 'HTML5 & Modern CSS',
    category: 'web',
    icon: 'fa-brands fa-css3-alt',
    tag: 'UI & Layout',
    level: 92,
    desc: '시맨틱 웹 표준, Flexbox/Grid, 애니메이션 및 모바일 반응형'
  },
  {
    name: 'Git & GitHub',
    category: 'tools',
    icon: 'fa-brands fa-git-alt',
    tag: 'Version Control',
    level: 88,
    desc: '브랜치 전략, 협업 커밋 컨벤션, PR 코드 리뷰 및 GitHub Pages'
  },
  {
    name: 'Linux / Ubuntu',
    category: 'tools',
    icon: 'fa-brands fa-linux',
    tag: 'OS Environment',
    level: 82,
    desc: 'Shell 명령어, 파일 권한 및 프로세스 관리, SSH 원격 접속'
  },
  {
    name: 'Data Structures',
    category: 'cs',
    icon: 'fa-solid fa-diagram-project',
    tag: 'CS Fundamentals',
    level: 92,
    desc: '배열, 링크드리스트, 스택/큐, 해시테이블, 트리, 그래프 직접 구현'
  },
  {
    name: 'Algorithms & PS',
    category: 'cs',
    icon: 'fa-solid fa-brain',
    tag: 'Problem Solving',
    level: 88,
    desc: '정렬/탐색, BFS/DFS, 다익스트라, DP(동적 계획법), 그리디'
  },
  {
    name: 'Operating Systems',
    category: 'cs',
    icon: 'fa-solid fa-server',
    tag: 'CS Fundamentals',
    level: 85,
    desc: '프로세스와 스레드 동기화, 데드락 방지, 가상 메모리 및 파일 시스템'
  },
  {
    name: 'Database & SQL',
    category: 'cs',
    icon: 'fa-solid fa-database',
    tag: 'Relational DB',
    level: 82,
    desc: '정규화, 인덱싱 원리, 트랜잭션 ACID, 관계형 DB 쿼리 최적화'
  }
];

function initSkills() {
  const container = document.getElementById('skillsContainer');
  const tabs = document.querySelectorAll('.skills-tabs .tab-btn');
  if (!container) return;

  function renderSkills(category = 'all') {
    container.innerHTML = '';
    const filtered = category === 'all' 
      ? skillsData 
      : skillsData.filter(s => s.category === category);

    filtered.forEach(skill => {
      const card = document.createElement('div');
      card.className = 'skill-card';
      card.innerHTML = `
        <div class="skill-top">
          <div class="skill-icon"><i class="${skill.icon}"></i></div>
          <div class="skill-info">
            <h4>${skill.name}</h4>
            <span>${skill.tag}</span>
          </div>
        </div>
        <p class="skill-desc">${skill.desc}</p>
        <div class="skill-bar-wrap">
          <div class="skill-bar" style="width: ${skill.level}%;"></div>
        </div>
      `;
      container.appendChild(card);
    });
  }

  tabs.forEach(tab => {
    tab.addEventListener('click', () => {
      tabs.forEach(t => t.classList.remove('active'));
      tab.classList.add('active');
      renderSkills(tab.dataset.category);
    });
  });

  renderSkills('all');
}

/* ==========================================================================
   5. Projects Data, Filter & Modal
   ========================================================================== */
const projectsData = [
  {
    id: 'filedefencer',
    title: 'filedefencer',
    category: 'system',
    categoryLabel: '시스템 프로그래밍',
    icon: 'fa-solid fa-shield-halved',
    summary: 'Linux 실시간 파일 행위 분석 기반 악성 활동 탐지 및 대응 도구',
    description: `
      <p><strong>프로젝트명:</strong> filedefencer</p>
      <p><strong>부제목:</strong> Linux 실시간 파일 행위 분석 기반 악성 활동 탐지 및 대응 도구</p>
      <br>
      <p><strong>프로젝트 개요:</strong> Linux 환경에서 파일의 변화를 실시간으로 감시하고, 파일 관련 행위를 분석하여 악성 활동을 탐지하고 대응하는 시스템 도구입니다.</p>
      <br>
      <p><strong>핵심 방향:</strong></p>
      <ul style="padding-left: 20px; line-height: 1.8;">
        <li>inotify를 활용한 파일 시스템 이벤트 실시간 감시</li>
        <li>수집한 파일 행위 정보를 바탕으로 의심스러운 활동 분석</li>
        <li>악성 활동으로 판단되는 행위에 대한 탐지 및 대응</li>
      </ul>
      <br>
      <p><strong>개발 환경:</strong> C, Linux</p>
    `,
    tags: ['C', 'Linux', 'inotify', 'File System', '실시간 모니터링']
  }
];

function initProjects() {
  const container = document.getElementById('projectsContainer');
  const modal = document.getElementById('projectModal');
  const modalContent = document.getElementById('modalContent');
  const modalCloseBtn = document.getElementById('modalCloseBtn');
  if (!container) return;

  function renderProjects() {
    container.innerHTML = '';
    projectsData.forEach(p => {
      const card = document.createElement('div');
      card.className = 'project-card';
      card.innerHTML = `
        <div class="project-banner">
          <div class="project-banner-pattern"></div>
          <i class="${p.icon} project-icon-large"></i>
          <span class="project-badge-tag">${p.categoryLabel}</span>
        </div>
        <div class="project-body">
          <h3 class="project-title">${p.title}</h3>
          <p class="project-desc">${p.summary}</p>
          <div class="project-tags">
            ${p.tags.map(t => `<span class="tech-tag">${t}</span>`).join('')}
          </div>
          <div class="project-links">
            <button class="link-btn open-modal-btn" data-id="${p.id}" style="background:none; border:none; cursor:pointer;">
              <i class="fa-solid fa-circle-info"></i> 상세 보기
            </button>
          </div>
        </div>
      `;
      container.appendChild(card);
    });

    // Attach modal trigger
    container.querySelectorAll('.open-modal-btn').forEach(btn => {
      btn.addEventListener('click', () => {
        const proj = projectsData.find(item => item.id === btn.dataset.id);
        if (proj) openModal(proj);
      });
    });
  }

  function openModal(proj) {
    modalContent.innerHTML = `
      <div style="display: flex; align-items: center; gap: 14px; margin-bottom: 16px;">
        <i class="${proj.icon}" style="font-size: 2rem; color: var(--accent-cyan);"></i>
        <div>
          <span class="section-tag" style="margin-bottom: 4px;">${proj.categoryLabel}</span>
          <h2 style="font-size: 1.5rem;">${proj.title}</h2>
        </div>
      </div>
      <div style="margin: 20px 0; color: var(--text-secondary); line-height: 1.7;">
        ${proj.description}
      </div>
      <div class="project-tags" style="margin-bottom: 24px;">
        ${proj.tags.map(t => `<span class="tech-tag">${t}</span>`).join('')}
      </div>
    `;
    modal.classList.add('active');
  }

  function closeModal() {
    modal.classList.remove('active');
  }

  if (modalCloseBtn) {
    modalCloseBtn.addEventListener('click', closeModal);
  }

  if (modal) {
    modal.addEventListener('click', (e) => {
      if (e.target === modal) closeModal();
    });
  }

  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && modal && modal.classList.contains('active')) {
      closeModal();
    }
  });

  renderProjects();
}

/* ==========================================================================
   6. Interactive Developer Terminal Simulator
   ========================================================================== */
function initTerminal() {
  const terminalInput = document.getElementById('terminalInput');
  const terminalHistory = document.getElementById('terminalHistory');
  const terminalScreen = document.getElementById('terminalScreen');
  if (!terminalInput || !terminalHistory) return;

  const commands = {
    help: () => `
      <div style="color: var(--accent-cyan); font-weight: bold; margin-bottom: 6px;">사용 가능한 명령어 목록:</div>
      <table class="term-help-table">
        <tr><td class="term-cmd">whoami</td><td>박원호 소개 및 전공 정보 출력</td></tr>
        <tr><td class="term-cmd">skills</td><td>보유 기술 스택 및 언어 목록 요약</td></tr>
        <tr><td class="term-cmd">projects</td><td>주요 대표 프로젝트 목록 출력</td></tr>
        <tr><td class="term-cmd">contact</td><td>이메일 및 GitHub 프로필 링크 표시</td></tr>
        <tr><td class="term-cmd">github</td><td>박원호의 GitHub 페이지 열기</td></tr>
        <tr><td class="term-cmd">theme</td><td>다크 / 라이트 모드 전환</td></tr>
        <tr><td class="term-cmd">matrix</td><td>개발자 감성 매트릭스 텍스트 출력</td></tr>
        <tr><td class="term-cmd">date</td><td>현재 시간 및 학기 정보 출력</td></tr>
        <tr><td class="term-cmd">clear</td><td>터미널 화면 초기화</td></tr>
      </table>
    `,
    whoami: () => `
      <div><strong>[이름]</strong> 박원호 (Wonho Park)</div>
      <div><strong>[전공]</strong> 컴퓨터공학 (Computer Science & Engineering)</div>
      <div><strong>[소개]</strong> 탄탄한 CS 기초 지식을 바탕으로 성능과 가치를 동시에 추구하는 개발자입니다.</div>
      <div><strong>[GitHub]</strong> <a href="https://github.com/WHgit101" target="_blank" style="color: var(--accent-cyan);">WHgit101</a></div>
    `,
    skills: () => `
      <div><strong>Languages:</strong> C/C++, Python, JavaScript/TypeScript, Java, SQL</div>
      <div><strong>Web Dev:</strong> HTML5, CSS3, React, Node.js, Express, REST APIs</div>
      <div><strong>Systems:</strong> Linux, POSIX Socket, Git/GitHub, Docker Basics</div>
      <div><strong>CS Theory:</strong> Data Structures, Algorithms, OS, Computer Networks</div>
    `,
    projects: () => `
      <div>1. <span style="color: var(--accent-cyan);">filedefencer</span> - Linux 실시간 파일 행위 분석 기반 악성 활동 탐지 및 대응 도구</div>
    `,
    contact: () => `
      <div>Email: <span style="color: var(--accent-cyan);">kt97110103@gmail.com</span></div>
      <div>GitHub: <a href="https://github.com/WHgit101" target="_blank" style="color: var(--accent-cyan);">https://github.com/WHgit101</a></div>
    `,
    github: () => {
      window.open('https://github.com/WHgit101', '_blank');
      return `Opening <a href="https://github.com/WHgit101" target="_blank" style="color: var(--accent-cyan);">https://github.com/WHgit101</a> in new tab...`;
    },
    theme: () => {
      const themeToggle = document.getElementById('themeToggle');
      if (themeToggle) themeToggle.click();
      return `테마가 전환되었습니다.`;
    },
    sudo: () => `
      <span style="color: #ef4444;">Permission denied:</span> You are a valued guest, not root! :)
    `,
    matrix: () => `
      <div style="color: #22c55e; font-family: monospace; line-height: 1.4;">
        01010111 01001111 01001110 01001000 01001111<br>
        [SYSTEM BREACH]: The Matrix has you, Neo...<br>
        Code is poetry. Stay curious and keep building!
      </div>
    `,
    date: () => `
      <div>Current Date: ${new Date().toLocaleString('ko-KR')}</div>
      <div>Status: Passionately coding & learning CS!</div>
    `,
    clear: () => {
      terminalHistory.innerHTML = '';
      return '';
    }
  };

  terminalInput.addEventListener('keydown', (e) => {
    if (e.key === 'Enter') {
      const inputVal = terminalInput.value.trim();
      if (!inputVal) return;

      const lowerCmd = inputVal.toLowerCase();

      // Append input line
      const userLine = document.createElement('div');
      userLine.innerHTML = `<span class="prompt-path">wonho@cs-hub</span>:<span class="prompt-symbol">~$</span> <span>${escapeHTML(inputVal)}</span>`;
      terminalHistory.appendChild(userLine);

      // Process command
      if (commands[lowerCmd]) {
        const output = commands[lowerCmd]();
        if (output) {
          const outEl = document.createElement('div');
          outEl.className = 'term-output';
          outEl.innerHTML = output;
          terminalHistory.appendChild(outEl);
        }
      } else {
        const errEl = document.createElement('div');
        errEl.className = 'term-output';
        errEl.innerHTML = `<span style="color: #ef4444;">command not found:</span> ${escapeHTML(inputVal)}. Type <span style="color: #fbbf24;">'help'</span> for list of commands.`;
        terminalHistory.appendChild(errEl);
      }

      terminalInput.value = '';
      terminalScreen.scrollTop = terminalScreen.scrollHeight;
    }
  });

  function escapeHTML(str) {
    return str.replace(/[&<>"']/g, (m) => ({
      '&': '&amp;',
      '<': '&lt;',
      '>': '&gt;',
      '"': '&quot;',
      "'": '&#39;'
    })[m]);
  }
}

/* ==========================================================================
   7. Contact & Toast Notifications
   ========================================================================== */
function initContact() {
  const copyBtn = document.getElementById('copyEmailBtn');
  const emailText = document.getElementById('emailText');
  const contactForm = document.getElementById('contactForm');

  if (copyBtn && emailText) {
    copyBtn.addEventListener('click', () => {
      const email = emailText.textContent.trim();
      navigator.clipboard.writeText(email).then(() => {
        showToast(`이메일 주소(${email})가 클립보드에 복사되었습니다!`, 'success');
        copyBtn.textContent = '복사됨!';
        setTimeout(() => {
          copyBtn.textContent = '복사하기';
        }, 2000);
      }).catch(() => {
        showToast('클립보드 복사에 실패했습니다. 직접 복사해주세요.', 'error');
      });
    });
  }

  if (contactForm) {
    contactForm.addEventListener('submit', (e) => {
      e.preventDefault();
      const name = document.getElementById('senderName').value;
      showToast(`${name} 님, 메시지가 성공적으로 접수되었습니다. 곧 연락드리겠습니다!`, 'success');
      contactForm.reset();
    });
  }
}

function showToast(message, type = 'info') {
  const container = document.getElementById('toastContainer');
  if (!container) return;

  const toast = document.createElement('div');
  toast.className = 'toast';

  let icon = '<i class="fa-solid fa-circle-info" style="color: var(--accent-cyan);"></i>';
  if (type === 'success') {
    icon = '<i class="fa-solid fa-circle-check" style="color: var(--accent-emerald);"></i>';
  } else if (type === 'error') {
    icon = '<i class="fa-solid fa-circle-xmark" style="color: #ef4444;"></i>';
  }

  toast.innerHTML = `
    ${icon}
    <span>${message}</span>
  `;

  container.appendChild(toast);

  // Trigger animation
  setTimeout(() => toast.classList.add('show'), 50);

  // Auto remove
  setTimeout(() => {
    toast.classList.remove('show');
    setTimeout(() => toast.remove(), 400);
  }, 3200);
}

/* ==========================================================================
   8. Navigation & Scrollspy
   ========================================================================== */
function initNavigation() {
  const mobileToggle = document.getElementById('mobileToggle');
  const navLinks = document.getElementById('navLinks');
  const navLinkItems = document.querySelectorAll('.nav-link');
  const sections = document.querySelectorAll('section');

  if (mobileToggle && navLinks) {
    mobileToggle.addEventListener('click', () => {
      navLinks.classList.toggle('open');
      const isOpen = navLinks.classList.contains('open');
      mobileToggle.innerHTML = isOpen 
        ? '<i class="fa-solid fa-xmark"></i>' 
        : '<i class="fa-solid fa-bars"></i>';
    });

    navLinkItems.forEach(item => {
      item.addEventListener('click', () => {
        navLinks.classList.remove('open');
        mobileToggle.innerHTML = '<i class="fa-solid fa-bars"></i>';
      });
    });
  }

  // Scrollspy
  window.addEventListener('scroll', () => {
    let current = '';
    const scrollPos = window.pageYOffset + 120;

    sections.forEach(section => {
      const top = section.offsetTop;
      const height = section.offsetHeight;
      if (scrollPos >= top && scrollPos < top + height) {
        current = section.getAttribute('id');
      }
    });

    navLinkItems.forEach(link => {
      link.classList.remove('active');
      if (link.getAttribute('href') === `#${current}`) {
        link.classList.add('active');
      }
    });
  });
}
