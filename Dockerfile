FROM node:22-alpine
RUN apk add --no-cache tzdata
WORKDIR /app
COPY package.json package-lock.json* ./
RUN npm install --omit=dev && npm cache clean --force
COPY src ./src
COPY public ./public
ENV PORT=8090 DATA_DIR=/data TZ=Europe/Copenhagen NODE_ENV=production
VOLUME /data
EXPOSE 8090
CMD ["node", "src/server.js"]
