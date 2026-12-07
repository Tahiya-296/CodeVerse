FROM node:22-bookworm-slim

WORKDIR /app

RUN apt-get update \
    && apt-get install -y --no-install-recommends build-essential flex bison \
    && rm -rf /var/lib/apt/lists/*

COPY package.json package-lock.json ./
RUN npm ci --include=dev

COPY . .
RUN node compiler/build.mjs --test && npm run build -- --mode render

ENV NODE_ENV=production
USER node
EXPOSE 10000
CMD ["node", "server/render.js"]
