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
  initStartAtProjects();
});

/* 처음 열면(해시 없이) 프로젝트(filedefencer) 영역부터 보이도록 이동 */
function initStartAtProjects() {
  if (window.location.hash) return;
  if ('scrollRestoration' in history) history.scrollRestoration = 'manual';
  const go = () => {
    const target = document.getElementById('projects');
    if (!target) return;
    const top = target.getBoundingClientRect().top + window.pageYOffset - 72;
    window.scrollTo({ top: Math.max(0, top), behavior: 'instant' });
  };
  go();
  window.addEventListener('load', () => { go(); setTimeout(go, 150); });
}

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
const FILEDEFENCER_URL = 'https://github.com/WHgit101/WHgit101.github.io/tree/main/Filedefencer/Filedefencer';

const projectsData = [
  {
    id: 'filedefencer',
    title: 'filedefencer',
    category: 'system',
    categoryLabel: '시스템 프로그래밍',
    icon: 'fa-solid fa-shield-halved',
    link: FILEDEFENCER_URL,
    summary: 'Linux 실시간 파일 행위 분석 기반 악성 활동 탐지 및 대응 서비스. 방화벽(ufw·iptables)처럼 백그라운드에 상주하며, 등록한 폴더의 파일 변화를 inotify로 감시하고 랜섬웨어 유사 행위가 감지되면 의심 파일을 격리합니다.',
    highlights: [
      ['상주 서비스', 'start·stop·status·add·delete 등 ufw 스타일 명령, systemd 유닛 지원'],
      ['점수 기반 탐지', '최근 10초 행위를 0~100점으로 계산해 NORMAL · WARN · DANGER 판정'],
      ['안전한 격리', '기록 → 이동 → 완료 순서로 강제 종료 후에도 자동 복구']
    ],
    description: `
      <div class="detail-block">
        <h4>프로젝트 개요</h4>
        <p><strong>filedefencer</strong>는 C로 작성한 Linux 파일 행위 분석 서비스입니다. 보호할 디렉토리를 규칙으로 등록하면 서비스가 상주하면서 inotify로 파일 생성·수정·삭제·이름 변경을 실시간 수집하고, 최근 10초의 행위를 점수로 판정해 랜섬웨어와 비슷한 행동이 나타나면 의심 파일을 격리 디렉토리로 옮겨 기록합니다. 처음에는 직접 실행하는 도구였으나, 피드백을 반영해 서비스 형태로 재설계했습니다.</p>
      </div>

      <div class="detail-block">
        <h4>핵심 기능</h4>
        <ul>
          <li><strong>서비스와 방화벽식 제어</strong> - 단일 실행 파일이 CLI와 데몬을 겸하고, Unix 소켓(0600)으로 명령을 전달합니다. <code>start · stop · restart · reload · status</code>, 보호 규칙 <code>add · delete</code>, 정책 <code>mode · policy · logging</code>, 조회 <code>log · list · release</code></li>
          <li><strong>실시간 감시</strong> - 등록 폴더와 하위 폴더를 inotify로 감시하고, 새 하위 폴더는 자동으로 감시에 추가합니다.</li>
          <li><strong>위험도 점수</strong> - 파일 수정, 의심 이름 변경(.locked 등), 고엔트로피 쓰기(7.2 bits/byte 이상), 삭제, 랜섬 노트 파일, 여러 디렉토리 동시 변경을 1초 버킷 10초 창으로 합산해 30점 이상 WARN, 60점 이상 DANGER로 판정합니다.</li>
          <li><strong>격리와 복원</strong> - DANGER에서만 의심 파일을 격리하고, <code>list</code>로 조회, <code>release</code>로 원래 경로·권한 그대로 되돌립니다.</li>
          <li><strong>운영 모드</strong> - <code>enforce</code>(격리)와 <code>monitor</code>(탐지만)를 서비스 중단 없이 전환합니다.</li>
        </ul>
      </div>

      <div class="detail-block">
        <h4>설계와 안정성</h4>
        <ul>
          <li><strong>단일 프로세스·단일 스레드</strong> - <code>poll</code>로 inotify와 제어 소켓을 함께 기다려 프로세스 안에서는 잠금이 필요 없습니다.</li>
          <li><strong>격리 쓰기 순서</strong> - <code>PENDING</code> 기록(fsync) → <code>rename</code> → <code>chmod 0400</code> → <code>QUARANTINED</code>. 어느 지점에서 죽어도 재시작 때 manifest를 점검해 상태를 바로잡습니다.</li>
          <li><strong>동시 접근</strong> - 서비스·<code>list</code>·<code>release</code>가 같은 manifest(1200바이트 고정 레코드)를 <code>fcntl</code> 레코드 락으로 공유합니다. 중복 실행은 pid 파일 잠금으로 막습니다.</li>
          <li><strong>오류 처리</strong> - 오류마다 원인 메시지와 종료 코드 1~5로 구분하고, 잘못된 입력은 설정·데이터를 바꾸지 않습니다.</li>
        </ul>
      </div>

      <div class="detail-block">
        <h4>검증 결과</h4>
        <div class="detail-stats">
          <div><strong>17 · 22 · 84</strong><span>요구사항 · 기능 · 함수</span></div>
          <div><strong>29 / 30</strong><span>자동 시험 통과</span></div>
          <div><strong>95점</strong><span>시연 최고 점수 (격리 23건)</span></div>
        </div>
        <p style="margin-top: 10px;">요구사항 → 기능 → 함수 → 시험을 ID로 연결한 명세서를 작성하고, Ubuntu 26.04에서 systemd 설치·시작·중지까지 확인했습니다.</p>
      </div>

      <div class="detail-block">
        <h4>개발 환경</h4>
        <p>C(gnu11), Linux, inotify · Unix socket · fcntl · sigaction · rename, systemd, 외부 라이브러리 없음</p>
      </div>
    `,
    tags: ['C', 'Linux', 'inotify', 'systemd', 'Unix Socket', 'fcntl', '시스템 프로그래밍']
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
          ${p.highlights ? `<ul class="project-highlights">${p.highlights.map(h => `<li><strong>${h[0]}</strong><span>${h[1]}</span></li>`).join('')}</ul>` : ''}
          <div class="project-tags">
            ${p.tags.map(t => `<span class="tech-tag">${t}</span>`).join('')}
          </div>
          <div class="project-links">
            <button class="link-btn open-modal-btn" data-id="${p.id}" style="background:none; border:none; cursor:pointer;">
              <i class="fa-solid fa-circle-info"></i> 상세 소개
            </button>
            ${p.link ? `<a class="link-btn" href="${p.link}" target="_blank" rel="noopener noreferrer"><i class="fa-brands fa-github"></i> 자세히 보기</a>` : ''}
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
      ${proj.link ? `<a class="btn btn-primary" href="${proj.link}" target="_blank" rel="noopener noreferrer" style="width: 100%; justify-content: center;"><i class="fa-brands fa-github"></i> 자세히 보기 (GitHub)</a>` : ''}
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
      <div>1. <span style="color: var(--accent-cyan);">filedefencer</span> - Linux 실시간 파일 행위 분석 기반 악성 활동 탐지 및 대응 서비스</div>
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
